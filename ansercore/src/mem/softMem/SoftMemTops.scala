// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

package ansercore.mem.softMem

import ansercore.backend.{Backend, BackendParameters}
import ansercore.backend.Bundles.BundleParams
import ansercore.backend.exu.ExuModel
import ansercore.frontend.Frontend
import ansercore.frontend.ifu.icache.ICacheL2IO
import ansercore.BackendFetchAction
import chisel3._
import chisel3.util._

/** Compact, passive probes shared by the two Verilator runners. */
abstract class SoftMemTop(p: BundleParams, makeBackend: BundleParams => Backend) extends Module {
  val mtip = IO(Input(Bool()))
  val retired = IO(Output(UInt(64.W)))
  val cause = IO(Output(UInt(64.W)))
  val tval = IO(Output(UInt(64.W)))
  val epc = IO(Output(UInt(64.W)))
  val head = IO(Output(UInt(p.robIndexWidth.W)))
  val occupancy = IO(Output(UInt(p.robIndexWidth.W)))
  val pending = IO(Output(UInt(p.uop.wbCountWidth.W)))
  val recovering = IO(Output(Bool()))
  val redirect = IO(Output(Bool()))
  val replay = IO(Output(Bool()))
  val fenceI = IO(Output(Bool()))
  val redirectTarget = IO(Output(UInt(64.W)))
  val lqFree = IO(Output(UInt(8.W)))
  val sqFree = IO(Output(UInt(8.W)))
  val backend = Module(makeBackend(p))
  val lsu = Module(new SoftMem(p))
  val mem = backend.io.mem
  mem <> lsu.io.mem
  backend.io.platform := 0.U.asTypeOf(backend.io.platform)
  backend.io.platform.mtip := mtip
  private val csr = backend.io.debug.csr.machine
  retired := csr.minstret
  cause := csr.mcause
  tval := csr.mtval
  epc := csr.mepc
  head := mem.commit.pendingPtr.toUInt
  occupancy := backend.io.debug.rob.occupancy
  pending := backend.io.debug.rob.head.pendingWB
  recovering := backend.io.debug.rob.recovering
  redirect := backend.io.frontend.redirect.valid
  replay := redirect && backend.io.frontend.redirect.bits.fetchAction === BackendFetchAction.replayInst
  redirectTarget := backend.io.frontend.redirect.bits.target << 1
  fenceI := backend.io.frontend.fencei
  lqFree := backend.io.debug.dispatch.lqFreeCount
  sqFree := backend.io.debug.dispatch.sqFreeCount
}

/** Directed, single-instruction fetch blocks. Tests provide byte PCs and drive refetch on redirect. */
class SoftMemBackendTop(
  p: BundleParams = BundleParams(),
  factory: BundleParams => Backend = p => new Backend(p, exuModel = ExuModel.Dpi()),
)
    extends SoftMemTop(p, factory) {
  val valid = IO(Input(Bool()))
  val ready = IO(Output(Bool()))
  val instruction = IO(Input(UInt(32.W)))
  val pc = IO(Input(UInt(64.W)))
  val stream = backend.io.frontend.fromIFU
  val index = RegInit(0.U(log2Ceil(2 * p.ftqEntries).W))
  val pcs = Reg(Vec(2 * p.ftqEntries, UInt(BackendParameters.pcWidth.W)))
  stream.foreach { lane =>
    lane.valid := false.B
    lane.bits := 0.U.asTypeOf(lane.bits)
  }
  val first = stream.head
  first.valid := valid
  first.bits.inst := instruction
  first.bits.ftqPtr.flag := index(index.getWidth - 1)
  first.bits.ftqPtr.value := index(index.getWidth - 2, 0)
  first.bits.endOffset := 1.U
  first.bits.isLastInFetchBlock := true.B
  ready := first.ready
  when(first.fire) {
    pcs(index) := pc >> 1
    index := index + 1.U
  }
  for (q <- backend.io.frontend.predQuery) {
    val position = Cat(q.req.ptr.flag, q.req.ptr.value)
    q.resp.cfiPC := pcs(position)
    q.resp.taken := false.B
    q.resp.target := pcs(position) + 2.U
  }
}

/** Real frontend, backend and LSU with Bare instruction translation and one external ICache port. */
class SoftMemSimTop(
  p: BundleParams = BundleParams(),
  factory: BundleParams => Backend = p => new Backend(p, exuModel = ExuModel.Dpi()),
)
    extends SoftMemTop(p, factory) {
  val resetVector = IO(Input(UInt(BackendParameters.pcWidth.W)))
  val ramBase = IO(Input(UInt(64.W)))
  val ramSize = IO(Input(UInt(64.W)))
  val l2 = IO(new ICacheL2IO)
  require(l2.resp.bits.data.getWidth == 256)
  val frontend = Module(new Frontend)
  frontend.io.resetVector := resetVector
  frontend.io.backend <> backend.io.frontend
  l2 <> frontend.io.l2
  val mmu = frontend.io.mmu
  mmu.itlb.resp := 0.U.asTypeOf(mmu.itlb.resp)
  mmu.itlb.resp.hit := true.B
  mmu.itlb.resp.ppn := RegEnable(mmu.itlb.req.bits.vpn, mmu.itlb.req.valid)
  private def allowed(pa: UInt): Bool = pa >= ramBase && (pa - ramBase) < ramSize
  mmu.pmp.resp.allowFetch := allowed(mmu.pmp.pAddr)
  mmu.pmp.resp.allowLoad := true.B
  mmu.pmp.resp.allowStore := true.B
  mmu.pma.resp.allowFetch := allowed(mmu.pma.pAddr)
  mmu.pma.resp.allowLoad := true.B
  mmu.pma.resp.allowStore := true.B
  mmu.pma.resp.cacheable := true.B
  mmu.pma.resp.memory := true.B
}
