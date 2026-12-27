// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

package ansercore.backend

import chisel3._
import chisel3.simulator.EphemeralSimulator._
import chisel3.simulator.scalatest.ChiselSim
import chisel3.util.Valid
import org.scalatest.flatspec.AnyFlatSpec

import ansercore.backend.Bundles._
import ansercore.backend.datapath.WbDataPath
import ansercore.backend.decode.{Decode, DecodeTables}
import ansercore.backend.dispatch.{BusyTable, DispatchParams}
import ansercore.backend.issue.{Entries, Entry, IssueParams, IssueTimer, WbWakeUp}

import ansercore.mem.AnsMemFeedbackAction

/** AnserCore WB and migration cycle protocols. The port lists and tag expectations are independent test vectors. */
class TimingV3Spec extends AnyFlatSpec with ChiselSim {
  override def buildDir: java.nio.file.Path =
    svsim.Workspace.getProjectRootOrCwd.resolve("out").resolve("chiselsim")

  private val p                         = BundleParams()
  private def clear(signal: Data): Unit = signal match {
    case x: AnsMemFeedbackAction.Type => x.poke(AnsMemFeedbackAction.retryIq)
    case x: Bool                      => x.poke(false.B)
    case x: UInt                      => x.poke(0.U)
    case x: Vec[_]                    => x.foreach(clear)
    case x: Record                    => x.elements.values.foreach(clear)
    case x                            => fail(s"Unsupported input $x")
  }

  "Actual WB connectivity" should "retain mixed sources and remove integer edges only from FP-only operands" in {
    val ints     = (0 until 6).toList
    val fps      = (6 until 11).toList
    val both     = ints ++ fps
    val expected = Map(
      "Int-IQ0" -> List(ints, ints),
      "Int-IQ1" -> List(ints, ints),
      "Int-IQ2" -> List(ints, ints),
      "FP-IQ0"  -> List(both, fps, fps),
      "FP-IQ1"  -> List(fps, fps, fps),
      "LDU0"    -> List(ints),
      "LDU1"    -> List(ints),
      "STA0"    -> List(ints),
      "STD0"    -> List(both),
    )
    assert(IssueParams.allIQs.map(_.name).toSet == expected.keySet)
    for (q <- IssueParams.allIQs) {
      val actual = (0 until q.numSrc).map(s => q.wbSourcesFor(s).map(q.wbWakeUpIndices))
      assert(actual == expected(q.name), s"Unexpected writeback sources for ${q.name}: $actual")
    }
  }

  it should "cover every scalar decode row that can reach either FP queue" in {
    val routes = DispatchParams.multiIQGroups.flatMap(g => g.fuTypes.flatMap(f => g.exuIdx.map(f -> _))) ++
      DispatchParams.singleIQ
    val fp     = routes.collect {
      case (fu, exu) if Set(3, 4).contains(DispatchParams.exuToIQ(exu)) =>
        fu -> DispatchParams.exuToIQ(exu)
    }
    assert(
      fp.toSet == Set(
        FuType.falu -> 3,
        FuType.falu -> 4,
        FuType.fmac -> 3,
        FuType.fmac -> 4,
        FuType.fcvt -> 3,
        FuType.fdiv -> 3,
      )
    )
    val seen   = for {
      (pattern, row: Decode) <- DecodeTables.flat.toSeq
      (fu, iq)               <- fp if row.fuType == fu
    } yield {
      for ((kind, slot) <- row.sources.zipWithIndex if kind == SrcType.integer) {
        assert(fu == FuType.fcvt && iq == 3 && slot == 0, s"Unexpected integer input on $pattern at $iq/$slot")
      }
      fu -> iq
    }
    assert(seen.toSet == fp.toSet)
  }

  "Shared integer ports" should "suppress killed producers before selecting the surviving tag, row, bank and data" in {
    simulate(new WbDataPath(p)) { d =>
      d.io.branchAccepted.poke(true.B)
      Seq(d.io.flush, d.io.fromExu, d.io.fromLsu, d.io.fromLsuCompletion, d.io.fromUncertain.bits).foreach(clear)
      d.io.fromUncertain.valid.poke(false.B)
      d.reset.poke(true.B)
      d.clock.step()
      d.reset.poke(false.B)
      // Low ROB indices at the next wrap are younger than 254. The winner is older or equal.
      d.io.flush.valid.poke(true.B)
      d.io.flush.bits.robIdx.poke(254.U)
      for {
        (port, order) <- Seq(0 -> Seq(0, 5), 1 -> Seq(2, 1, 6), 2 -> Seq(4, 3, 8))
        live          <- order
        dest          <- Seq(1, 3, 4, 37, 127, 128, 159, 176, 179)
        self          <- Seq(false, true)
      } {
        d.io.flush.bits.flushItself.poke(self.B)
        for (e <- order) {
          val src = d.io.fromExu(e)
          src.valid.poke(true.B)
          src.bits.robIdx.poke((if (e == live) 254 else 1).U)
          src.bits.intWen.poke(true.B)
          src.bits.pdest.poke((if (e == live) dest else 23 + e).U)
          src.bits.data.head.poke((0x2400 + e).U)
          d.io.toRob(e).valid.expect((e == live && !self).B)
        }
        val wb = d.io.toIntRf(port)
        wb.wen.expect((!self).B)
        if (!self) {
          wb.addr.expect(dest.U)
          wb.data.expect((0x2400 + live).U)
          d.io.intSelect(port).row.expect((BigInt(1) << (dest / 4)).U)
          d.io.intSelect(port).bank.expect((1 << (dest % 4)).U)
        }
        d.clock.step()
        order.foreach(e => d.io.fromExu(e).valid.poke(false.B))
      }
      d.io.flush.valid.poke(false.B)
      val load = d.io.fromLsu.head
      load.valid.poke(true.B)
      load.bits.pdest.poke(37.U)
      load.bits.intWen.poke(true.B)
      for {
        fault  <- Seq(false, true)
        replay <- Seq(false, true)
      } {
        load.bits.exceptionBits.poke((if (fault) 1 << ExceptionBits.loadAccessFault else 0).U)
        load.bits.replayInst.poke(replay.B)
        d.io.toIntRf(4).wen.expect((!fault && !replay).B)
        d.io.toRob(IssueParams.lsuResultCompletionBase).valid.expect(true.B)
        d.clock.step()
      }
    }
  }

  "Integer busy bits" should "clear exactly the written register including the last bank and honor reallocation" in {
    simulate(new BusyTable(p, 2, 180, 6, 1, 2, 1, isInt = true)) { d =>
      Seq(d.io.wbPregs, d.io.wakeUp, d.io.cancel, d.io.ldCancel, d.io.allocPregs).foreach(clear)
      d.reset.poke(true.B)
      d.clock.step()
      d.reset.poke(false.B)
      for {
        addr <- 0 until 180
        port <- 0 until 6
      } {
        val other = (addr + 4) % 180
        for ((a, j) <- Seq(addr, other).zipWithIndex) {
          d.io.read(j).req.poke(a.U)
          d.io.allocPregs(j).valid.poke(true.B)
          d.io.allocPregs(j).bits.poke(a.U)
        }
        d.clock.step()
        d.io.allocPregs(1).valid.poke(false.B)
        val wb    = d.io.wbPregs(port)
        wb.bits.poke(addr.U)
        wb.valid.poke(true.B)
        d.clock.step()
        d.io.allocPregs.head.valid.poke(false.B)
        d.io.read.head.busy.expect((addr != 0).B)
        d.io.read(1).busy.expect((other != 0).B)
        d.io.ldCancel.head.first.poke(true.B)
        d.io.wakeUp.head.valid.poke(true.B)
        d.io.wakeUp.head.bits.rfWen.poke(true.B)
        d.io.wakeUp.head.bits.pdest.poke(addr.U)
        d.io.wakeUp.head.bits.loadDependency(1).poke(1.U)
        d.io.cancel.head.intWen.poke(true.B)
        d.io.cancel.head.pdest.poke(addr.U)
        d.clock.step()
        wb.valid.poke(false.B)
        d.io.wakeUp.head.valid.poke(false.B)
        d.io.cancel.head.intWen.poke(false.B)
        d.io.ldCancel.head.first.poke(false.B)
        d.io.read.head.busy.expect(false.B)
        d.io.read.head.loadDependency.foreach(_.expect(0.U))
        d.io.read(1).busy.expect((other != 0).B)
      }
      // Two writes must not affect addresses with exchanged low bits.
      for (pair <- Seq((4, 9), (5, 8))) {
        for ((addr, i) <- Seq(pair._1, pair._2).zipWithIndex) {
          d.io.allocPregs(i).bits.poke(addr.U)
          d.io.allocPregs(i).valid.poke(true.B)
        }
        d.clock.step()
      }
      clear(d.io.allocPregs)
      for ((addr, i) <- Seq(4, 9).zipWithIndex) {
        val wb = d.io.wbPregs(i)
        wb.valid.poke(true.B)
        wb.bits.poke(addr.U)
      }
      d.clock.step()
      clear(d.io.wbPregs)
      for ((addr, busy) <- Seq(4 -> false, 5 -> true, 8 -> true, 9 -> false)) {
        d.io.read.head.req.poke(addr.U)
        d.io.read.head.busy.expect(busy.B)
      }
    }
  }

  "Load issue" should "retry a read denial, wait after uncertain Data1 and release only on matching LSU feedback" in {
    simulate(new Entry(p, IssueParams.memScheduler.iqs.head, isEnq = false)) { d =>
      val io            = d.io
      val feedback      = io.memFeedback.get.head
      Seq(
        io.enq,
        io.flush,
        io.transSel,
        io.movedWb.get,
        io.wakeUpFromWB,
        io.wakeUpFromIQ,
        io.data0Cancel,
        io.ldCancel,
        io.data0Resp,
        io.data1Resp,
        io.deqSel,
        io.deqPortIdxWrite,
        feedback,
      ).foreach(clear)
      d.reset.poke(true.B)
      d.clock.step()
      d.reset.poke(false.B)
      io.enq.valid.poke(true.B)
      val status        = io.enq.bits.status
      status.robIdx.poke(41.U)
      status.fuType.poke(FuType.ldu.U)
      status.issueTimer.poke(IssueTimer.saturated.U)
      status.srcStatus.foreach { src =>
        src.srcType.poke(SrcType.none.U)
        src.srcState.poke(SourceState.ready.U)
      }
      d.clock.step()
      io.enq.valid.poke(false.B)
      def issue(): Unit = {
        io.canIssue.expect(true.B)
        io.deqSel.poke(true.B)
        d.clock.step()
        io.deqSel.poke(false.B)
        io.issued.expect(true.B)
      }
      issue()
      val early         = io.data0Resp.head
      val late          = io.data1Resp.head
      early.valid.poke(true.B)
      early.bits.resp.poke(IssueRespType.block.U)
      late.valid.poke(true.B)
      late.bits.resp.poke(IssueRespType.success.U)
      io.nextValid.expect(true.B)
      io.nextIssued.expect(false.B)
      d.clock.step()
      clear(early)
      clear(late)
      for (release <- Seq(false, true)) {
        issue()
        d.clock.step()
        late.valid.poke(true.B)
        late.bits.resp.poke(IssueRespType.uncertain.U)
        io.nextValid.expect(true.B)
        io.nextIssued.expect(true.B)
        d.clock.step()
        clear(late)
        val terminal = if (release) feedback.late else feedback.early
        terminal.valid.poke(true.B)
        terminal.bits.robIdx.poke(42.U)
        terminal.bits.action.poke(AnsMemFeedbackAction.releaseIq)
        io.nextValid.expect(true.B)
        d.clock.step()
        io.issued.expect(true.B)
        terminal.bits.robIdx.poke(41.U)
        terminal.bits.action.poke(if (release) AnsMemFeedbackAction.releaseIq else AnsMemFeedbackAction.retryIq)
        io.nextValid.expect((!release).B)
        d.clock.step()
        clear(terminal)
        io.valid.expect((!release).B)
      }
    }
  }

  "FP-IQ0" should "preserve WB through enqueue history, migration and resident comparisons in each register domain" in {
    val q = IssueParams.fpScheduler.iqs.head.copy(numEntries = 6)
    simulate(new Entries(p, q)) { d =>
      val io                                                        = d.io
      Seq(
        io.flush,
        io.enq,
        io.wakeUpFromIQ,
        io.wakeUpFromWB,
        io.history,
        io.ldCancel,
        io.data0Cancel,
        io.data0Resp,
        io.data1Resp,
        io.deqSelOH,
      ).foreach(clear)
      def send(w: Valid[WbWakeUp], isInt: Boolean, addr: Int): Unit = {
        w.valid.poke(true.B)
        w.bits.intWen.poke(isInt.B)
        w.bits.fpWen.poke((!isInt).B)
        w.bits.pdest.poke(addr.U)
      }
      for {
        (slot, int, addr) <-
          Seq((0, true, 37), (0, true, 179), (0, false, 37), (1, false, 37), (1, false, 0), (2, false, 159))
        cycle             <- 0 to 2
        lane              <- 0 to 1
      } {
        clear(io.enq)
        clear(io.history)
        clear(io.wakeUpFromWB)
        d.reset.poke(true.B)
        d.clock.step()
        d.reset.poke(false.B)
        val entry = io.enq(lane)
        entry.valid.poke(true.B)
        entry.bits.status.fuType.poke((if (int) FuType.fcvt else FuType.fmac).U)
        entry.bits.status.robIdx.poke(17.U)
        entry.bits.status.issueTimer.poke(IssueTimer.saturated.U)
        entry.bits.status.srcStatus.foreach(_.srcType.poke(SrcType.none.U))
        val src   = entry.bits.status.srcStatus(slot)
        src.psrc.poke(addr.U)
        src.srcType.poke((if (int) SrcType.integer else SrcType.floating).U)
        src.srcState.poke(SourceState.waiting.U)
        val right = if (int) 1 else 6
        val wrong = if (int) 6 else 1
        for (now <- 0 to 2) {
          clear(io.wakeUpFromWB)
          if (addr < 160) send(io.wakeUpFromWB(wrong), !int, addr)
          if (now == cycle) send(io.wakeUpFromWB(right), int, addr)
          if (now == 1) io.othersEntryEnqSelVec(lane).expect((1 << lane).U)
          d.clock.step()
          entry.valid.poke(false.B)
          clear(io.history)
          if (now == 0) {
            if (addr < 160) send(io.history.wb(wrong), !int, addr)
            if (cycle == 0) send(io.history.wb(right), int, addr)
          }
          val bit = 1 << (if (now == 0) lane else lane + 2)
          io.valid.expect(bit.U)
          io.canIssue.expect((if (now >= cycle) bit else 0).U)
        }
        clear(io.wakeUpFromWB)
        d.clock.step()
        io.canIssue.expect((1 << (lane + 2)).U)
      }
    }
  }
}
