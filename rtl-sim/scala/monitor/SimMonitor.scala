// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

package monitor

import ansercore.BackendFetchAction
import ansercore.backend.{BackendDebugIO, BackendSimProbe}
import chisel3._
import _root_.probe.{ProbeBundle, ProbeModule}

object SimMonitor {
  def event[T <: ProbeBundle](gen: T): T =
    ProbeModule(gen, kind = "monitor", sink = "monitor_probe_push", extPrefix = "MonitorExt")

  def attach(debug: BackendDebugIO, signals: BackendSimProbe, retired: UInt, pcMatches: Bool): Unit = {
    val rab = signals.rab
    require(signals.params.xlen == 64 && signals.params.physicalRegWidth <= 8)
    require(signals.intWrites.size <= 32 && rab.info.size <= 32 && signals.params.commitWidth <= 64)
    for ((write, lane) <- signals.intWrites.zipWithIndex) {
      val e = event(new IntWritebackEvent)
      e.valid := write.wen && write.addr.orR
      e.lane  := lane.U
      e.pdest := write.addr
      e.data  := write.data
    }
    for ((info, lane) <- rab.info.zipWithIndex) {
      val e = event(new RabCommitEvent)
      e.valid := rab.isCommit && rab.commitValid(lane)
      e.lane  := lane.U
      e.ldest := info.ldest
      e.pdest := info.pdest
      e.rfWen := info.rfWen
      e.fpWen := info.fpWen
    }

    val retire = event(new RetireEvent)
    retire.valid        := debug.robCommits.commitValid.asUInt.orR
    retire.commitMask   := debug.robCommits.commitValid.asUInt
    retire.retireCount  := retired
    retire.destinations := signals.retiredDests
    retire.pcValid      := signals.retirePcValid && pcMatches
    retire.pc           := signals.retirePc

    val trap = event(new TrapEvent)
    trap.valid       := signals.trap.valid
    trap.isInterrupt := signals.trap.bits.isInterrupt
    trap.cause       := signals.trap.bits.cause
    trap.pc          := signals.trap.bits.pc
    trap.tval        := signals.trap.bits.trapValue

    val redirect = event(new RedirectEvent)
    redirect.valid       := signals.redirect.valid
    redirect.target      := signals.redirect.bits.target << 1
    redirect.fetchAction := signals.redirect.bits.fetchAction.asUInt
    redirect.mispredict  := signals.redirect.bits.mispredict
    redirect.replay      := signals.redirect.bits.fetchAction === BackendFetchAction.replayInst

    val fence = event(new FenceEvent)
    fence.valid  := signals.fenceI
    fence.fenceI := signals.fenceI

    val status = event(new RobStatusEvent)
    status.head       := signals.pendingPtr
    status.occupancy  := debug.rob.occupancy
    status.pendingWB  := debug.rob.head.pendingWB
    status.rabPending := signals.rabPending
    status.headValid  := debug.rob.head.valid
    status.headWfi    := debug.rob.head.isWfi
    status.recovering := debug.rob.recovering
    status.minstret   := debug.csr.machine.minstret
    status.mcause     := debug.csr.machine.mcause
    status.mepc       := debug.csr.machine.mepc
    status.mtval      := debug.csr.machine.mtval
  }
}
