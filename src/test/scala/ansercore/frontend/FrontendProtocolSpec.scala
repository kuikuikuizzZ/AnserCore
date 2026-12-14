package ansercore.frontend

import chisel3._
import chisel3.util._
import chiseltest._
import org.scalatest.flatspec.AnyFlatSpec
import org.scalatest.matchers.should.Matchers
import ansercore.{BackendFetchAction, BackendFrontendIO}
import ansercore.frontend.ftq.FTQPosition
import ansercore.backend.Bundles.BundleParams
import ansercore.backend.datapath.{FrontendPcService, RetirePcQuery}
import ansercore.backend.rob.{RobFlushInfo, RobFtqCommit, RobParams, RobRedirect}
import ansercore.backend.issue.IssueTestUtils.zero

/** Local protocol composition only. No frontend queue or predictor implementation is modeled as RTL. */
private class FrontendProtocolHarness extends Module {
  val p        = BundleParams()
  val io       = IO(new Bundle {
    val frontend = new BackendFrontendIO
    val query    = Input(Valid(new RetirePcQuery(p)))
    val response = Output(Valid(UInt(64.W)))
    val retired  = Input(Valid(new FTQPosition))
    val defer    = Input(Bool())
    val flush    = Input(Valid(new RobFlushInfo(p)))
  })
  val pc       = Module(new FrontendPcService(p))
  val redirect = Module(new RobRedirect(p, RobParams.from(p), 1))
  val commit   = Module(new RobFtqCommit)
  pc.io.read.foreach { r => r.valid := false.B; r.ftqPtr := 0.U.asTypeOf(r.ftqPtr); r.ftqOffset := 0.U }
  pc.io.bju.valid := false.B; pc.io.bju.ftqPtr := 0.U.asTypeOf(pc.io.bju.ftqPtr)
  pc.io.bju.ftqOffset                := 0.U; pc.io.bju.isRvc        := false.B
  pc.io.xretTarget                   := 0.U.asTypeOf(pc.io.xretTarget)
  pc.io.retire                       := io.query; io.response       := pc.io.response
  redirect.io.preciseBoundaryPending := true.B
  redirect.io.rob                    := io.flush
  redirect.io.branches               := 0.U.asTypeOf(redirect.io.branches)
  redirect.io.head                   := 0.U.asTypeOf(redirect.io.head)
  redirect.io.tail                   := 0.U.asTypeOf(redirect.io.tail)
  commit.io.retired                  := io.retired; commit.io.defer := io.defer
  commit.io.redirect                 := redirect.io.out
  io.frontend.predQuery              <> pc.io.predQuery
  io.frontend.redirect               := redirect.io.out
  io.frontend.commit                 := commit.io.commit
  io.frontend.fromIFU.foreach(_.ready := false.B)
  io.frontend.fencei                 := false.B
}

class FrontendProtocolSpec extends AnyFlatSpec with ChiselScalatestTester with Matchers {
  it should "capture responses before releasing a precise watermark across repeated FTQ generations" in {
    test(new FrontendProtocolHarness) { d =>
      zero(d.io.query); zero(d.io.retired); zero(d.io.flush); d.io.defer.poke(true.B)
      d.io.frontend.fromIFU.foreach { in => in.valid.poke(false.B); zero(in.bits) }
      d.io.frontend.predQuery.foreach(q => zero(q.resp))
      for (sequence <- 0 until 68) {
        val flag       = (sequence / 32 % 2) != 0
        val index      = sequence       % 32
        val pc         = 0x1000 + 24 * sequence
        val compressed = sequence       % 2 == 0
        val taken      = sequence       % 3 == 0
        val next       = if (taken) 0x8000 + 8 * sequence else pc + (if (compressed) 2 else 4)
        val offset     = if (compressed) 10 else 11
        d.io.query.valid.poke(true.B); d.io.query.bits.successor.poke(true.B)
        d.io.query.bits.ftqPtr.flag.poke(flag.B); d.io.query.bits.ftqPtr.value.poke(index.U)
        d.io.query.bits.ftqOffset.poke(offset.U); d.io.query.bits.isRvc.poke(compressed.B)
        d.io.frontend.predQuery(4).req.ptr.flag.expect(flag.B)
        d.io.frontend.predQuery(4).req.ptr.value.expect(index.U)
        d.io.frontend.predQuery(4).req.offset.expect(offset.U)
        d.io.frontend.predQuery(4).resp.cfiPC.poke((pc >> 1).U)
        d.io.frontend.predQuery(4).resp.taken.poke(taken.B)
        d.io.frontend.predQuery(4).resp.target.poke((next >> 1).U)
        d.io.retired.valid.poke(true.B); d.io.retired.bits.ptr.flag.poke(flag.B)
        d.io.retired.bits.ptr.value.poke(index.U); d.io.retired.bits.offset.poke(offset.U)
        d.io.frontend.commit.valid.expect(false.B); d.clock.step()
        d.io.query.valid.poke(false.B); d.io.retired.valid.poke(false.B)
        d.io.response.valid.expect(true.B); d.io.response.bits.expect(next.U)
        d.clock.step(sequence % 4 + 1)
        d.io.frontend.commit.valid.expect(false.B)
        d.io.flush.valid.poke(true.B); d.io.flush.bits.ftqValid.poke(true.B)
        d.io.flush.bits.ftqPtr.flag.poke(flag.B); d.io.flush.bits.ftqPtr.value.poke(index.U)
        d.io.flush.bits.ftqOffset.poke(offset.U); d.io.flush.bits.target.poke(next.U)
        d.io.flush.bits.fetchAction.poke(if (taken) BackendFetchAction.useTarget else BackendFetchAction.nextInst)
        d.io.frontend.redirect.valid.expect(false.B); d.clock.step(); d.io.flush.valid.poke(false.B)
        d.io.frontend.redirect.valid.expect(true.B); d.io.frontend.commit.valid.expect(false.B)
        d.io.frontend.redirect.bits.target.expect((next >> 1).U)
        d.clock.step()
        d.io.frontend.redirect.valid.expect(false.B); d.io.frontend.commit.valid.expect(true.B)
        d.io.frontend.commit.bits.ptr.flag.expect(flag.B); d.io.frontend.commit.bits.ptr.value.expect(index.U)
        d.io.frontend.commit.bits.offset.expect(offset.U)
        d.clock.step(); d.io.frontend.commit.valid.expect(false.B)
      }
    }
  }
}
