// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

package ansercore.sim

import ansercore.backend.{Backend, BackendDebugIO, BackendParameters, BackendSimProbe}
import ansercore.backend.Bundles.BundleParams
import ansercore.backend.exu.ExuModel
import ansercore.FrontendBackend
import ansercore.mem.MemModel
import ansercore.frontend.ifu.icache.ICacheL2IO
import ansercore.BackendFetchAction
import chisel3._
import chisel3.util._

/** Compact, passive probes shared by the two Verilator runners. */
abstract class SimTop(p: BundleParams) extends Module {
  val mtip                                                                   = IO(Input(Bool()))
  val msip                                                                   = IO(Input(Bool()))
  val retired                                                                = IO(Output(UInt(64.W)))
  val cause                                                                  = IO(Output(UInt(64.W)))
  val tval                                                                   = IO(Output(UInt(64.W)))
  val epc                                                                    = IO(Output(UInt(64.W)))
  val head                                                                   = IO(Output(UInt(p.robIndexWidth.W)))
  val occupancy                                                              = IO(Output(UInt(p.robIndexWidth.W)))
  val pending                                                                = IO(Output(UInt(p.uop.wbCountWidth.W)))
  val retirePcValid                                                          = IO(Output(Bool()))
  val retirePc                                                               = IO(Output(UInt(64.W)))
  val headValid                                                              = IO(Output(Bool()))
  val headWfi                                                                = IO(Output(Bool()))
  val recovering                                                             = IO(Output(Bool()))
  val redirect                                                               = IO(Output(Bool()))
  val replay                                                                 = IO(Output(Bool()))
  val fenceI                                                                 = IO(Output(Bool()))
  val redirectTarget                                                         = IO(Output(UInt(64.W)))
  val lqFree                                                                 = IO(Output(UInt(8.W)))
  val sqFree                                                                 = IO(Output(UInt(8.W)))
  protected def observe(debug: BackendDebugIO, probe: BackendSimProbe): Unit = {
    val csr = debug.csr.machine
    retired        := csr.minstret
    cause          := csr.mcause
    tval           := csr.mtval
    epc            := csr.mepc
    head           := probe.pendingPtr
    occupancy      := debug.rob.occupancy
    pending        := debug.rob.head.pendingWB
    retirePcValid  := probe.retirePcValid
    retirePc       := probe.retirePc
    headValid      := debug.rob.head.valid
    headWfi        := debug.rob.head.isWfi
    recovering     := debug.rob.recovering
    redirect       := probe.redirect.valid
    replay         := redirect && probe.redirect.bits.fetchAction === BackendFetchAction.replayInst
    redirectTarget := probe.redirect.bits.target << 1
    fenceI         := probe.fenceI
    lqFree         := debug.dispatch.lqFreeCount
    sqFree         := debug.dispatch.sqFreeCount
  }
}

/** Directed, single-instruction fetch blocks. Tests provide byte PCs and drive refetch on redirect. */
class BackendSimTop(p: BundleParams = BundleParams()) extends SimTop(p) {
  val backend  = Module(new Backend(p, exuModel = ExuModel.Dpi(), enableSimProbe = true))
  val memBlock = MemModel.SoftMemDpi().instantiate(p).get
  backend.io.mem           <> memBlock.io.mem
  backend.io.platform      := 0.U.asTypeOf(backend.io.platform)
  backend.io.platform.mtip := mtip
  backend.io.platform.msip := msip
  observe(backend.io.debug, backend.io.simProbe.get)
  val valid       = IO(Input(Bool()))
  val ready       = IO(Output(Bool()))
  val instruction = IO(Input(UInt(32.W)))
  val pc          = IO(Input(UInt(64.W)))
  val stream      = backend.io.frontend.fromIFU
  val index       = RegInit(0.U(log2Ceil(2 * p.ftqEntries).W))
  val pcs         = Reg(Vec(2 * p.ftqEntries, UInt(BackendParameters.pcWidth.W)))
  stream.foreach { lane =>
    lane.valid := false.B
    lane.bits  := 0.U.asTypeOf(lane.bits)
  }
  val first       = stream.head
  first.valid                   := valid
  first.bits.inst               := instruction
  first.bits.ftqPtr.flag        := index(index.getWidth - 1)
  first.bits.ftqPtr.value       := index(index.getWidth - 2, 0)
  first.bits.endOffset          := 1.U
  first.bits.isLastInFetchBlock := true.B
  ready                         := first.ready
  when(first.fire) {
    pcs(index) := pc >> 1
    index      := index + 1.U
  }
  for (q <- backend.io.frontend.predQuery) {
    val position = Cat(q.req.ptr.flag, q.req.ptr.value)
    q.resp.cfiPC  := pcs(position)
    q.resp.taken  := false.B
    q.resp.target := pcs(position) + 2.U
  }
}

/** Real frontend, backend and LSU with selectable simulator ITLB service and one external ICache port. */
class FrontendBackendSimTop(p: BundleParams = BundleParams()) extends SimTop(p) {
  val core = Module(
    new FrontendBackend(p, exuModel = ExuModel.Dpi(), memModel = MemModel.SoftMemDpi(), enableSimProbe = true)
  )
  core.io.platform := 0.U.asTypeOf(core.io.platform)
  core.io.platform.mtip := mtip
  core.io.platform.msip := msip
  observe(core.io.debug, core.io.simProbe.get)
  val resetVector         = IO(Input(UInt(BackendParameters.pcWidth.W)))
  val ramBase             = IO(Input(UInt(64.W)))
  val ramSize             = IO(Input(UInt(64.W)))
  val l2                  = IO(new ICacheL2IO)
  val externalItlb        = IO(Input(Bool()))
  val itlbReqValid        = IO(Output(Bool()))
  val itlbReqVpn          = IO(Output(UInt(core.io.mmu.itlb.req.bits.vpn.getWidth.W)))
  val itlbRespPpn         = IO(Input(UInt(core.io.mmu.itlb.resp.ppn.getWidth.W)))
  val itlbRespPageFault   = IO(Input(Bool()))
  val itlbRespAccessFault = IO(Input(Bool()))
  val mmuSatp             = IO(Output(UInt(64.W)))
  val mmuPrivilege        = IO(Output(UInt(2.W)))
  val mmuMstatus          = IO(Output(UInt(64.W)))
  val mmuPmpConfig        = IO(Output(UInt(128.W)))
  val mmuPmpAddress       = IO(Output(UInt(1024.W)))
  require(l2.resp.bits.data.getWidth == 256)
  core.io.resetVector := resetVector
  l2                  <> core.io.l2
  val mmu = core.io.mmu
  mmu.itlb.resp := 0.U.asTypeOf(mmu.itlb.resp)
  val identityPpn = RegEnable(mmu.itlb.req.bits.vpn, mmu.itlb.req.valid)
  mmu.itlb.resp.hit         := true.B
  mmu.itlb.resp.ppn         := Mux(externalItlb, itlbRespPpn, identityPpn)
  mmu.itlb.resp.pageFault   := externalItlb && itlbRespPageFault
  mmu.itlb.resp.accessFault := externalItlb && itlbRespAccessFault
  itlbReqValid              := mmu.itlb.req.valid
  itlbReqVpn                := mmu.itlb.req.bits.vpn
  val context = core.io.simProbe.get.mmuContext
  mmuSatp                 := context.satp
  mmuPrivilege            := context.privilege
  mmuMstatus              := context.mstatus
  mmuPmpConfig            := Cat(context.pmpConfig.reverse)
  mmuPmpAddress           := Cat(context.pmpAddress.reverse)
  private def allowed(pa: UInt): Bool = pa >= ramBase && (pa - ramBase) < ramSize
  mmu.pmp.resp.allowFetch := allowed(mmu.pmp.pAddr)
  mmu.pmp.resp.allowLoad  := true.B
  mmu.pmp.resp.allowStore := true.B
  mmu.pma.resp.allowFetch := allowed(mmu.pma.pAddr)
  mmu.pma.resp.allowLoad  := true.B
  mmu.pma.resp.allowStore := true.B
  mmu.pma.resp.cacheable  := true.B
  mmu.pma.resp.memory     := true.B
}
