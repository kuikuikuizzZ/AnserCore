// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

package ansercore.sim

import ansercore.backend.Bundles.BundleParams
import chisel3._
import chisel3.util.{Cat, PopCount}

/** Passive AM packing. Lane zero occupies the low Verilator word(s) of each bus. */
class AmSimTop(p: BundleParams = BundleParams()) extends FrontendBackendSimTop(p) {
  private val probe  = core.io.simProbe.get
  private val writes = probe.intWrites
  private val rab    = probe.rab
  private val trap   = probe.trap
  require(writes.size >= 3 && rab.info.size >= 3 && rab.info.size <= 32)
  require(p.xlen == 64 && p.physicalRegWidth <= 8)

  val am = IO(Output(new Bundle {
    val writeAddr     = UInt((writes.size * 32).W)
    val writeData     = UInt((writes.size * 64).W)
    val rabCount      = UInt(32.W)
    val rabA0         = UInt(rab.info.size.W)
    val rabA6         = UInt(rab.info.size.W)
    val rabValid      = UInt(rab.info.size.W)
    val rabDest       = UInt((rab.info.size * 32).W)
    val rabArchDest   = UInt((rab.info.size * 32).W)
    val rabIntWen     = UInt(rab.info.size.W)
    val pending       = UInt(32.W)
    val retiredDests  = UInt(32.W)
    val trapFire      = Bool()
    val interrupt     = Bool()
    val cause         = UInt(6.W)
    val pc            = UInt(64.W)
    val tval          = UInt(64.W)
    val retirePcValid = Bool()
    val retirePc      = UInt(64.W)
  }))
  // p0 is hardwired to zero. RAB lanes include FP destinations and eliminated moves.
  am.writeAddr := Cat(writes.reverse.map(w => Mux(w.wen, w.addr, 0.U).pad(32)))
  am.writeData     := Cat(writes.reverse.map(_.data))
  am.rabCount      := Mux(rab.isCommit, PopCount(rab.commitValid), 0.U)
  am.rabA0         := VecInit(rab.info.map(r => r.rfWen && r.ldest === 10.U)).asUInt
  am.rabA6         := VecInit(rab.info.map(r => r.rfWen && r.ldest === 16.U)).asUInt
  am.rabValid      := Mux(rab.isCommit, rab.commitValid.asUInt, 0.U)
  am.rabDest       := Cat(rab.info.reverse.map(_.pdest.pad(32)))
  am.rabArchDest   := Cat(rab.info.reverse.map(_.ldest.pad(32)))
  am.rabIntWen     := VecInit(rab.info.map(_.rfWen)).asUInt
  am.pending       := probe.rabPending
  am.retiredDests  := probe.retiredDests
  am.trapFire      := trap.valid
  am.interrupt     := trap.bits.isInterrupt
  am.cause         := trap.bits.cause
  am.pc            := trap.bits.pc
  am.tval          := trap.bits.trapValue
  am.retirePcValid := probe.retirePcValid
  am.retirePc      := probe.retirePc
  val mtime = IO(Input(UInt(64.W)))
  val meip  = IO(Input(Bool()))
  val seip  = IO(Input(Bool()))
  core.io.platform.meip       := meip
  core.io.platform.seip       := seip
  core.io.platform.time.valid := true.B
  core.io.platform.time.bits  := mtime
}
