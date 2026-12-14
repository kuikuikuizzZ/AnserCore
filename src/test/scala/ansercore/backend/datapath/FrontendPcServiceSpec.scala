package ansercore.backend.datapath

import ansercore.frontend.ftq.FTQPtr

import chisel3._
import chiseltest._
import org.scalatest.flatspec.AnyFlatSpec
import org.scalatest.matchers.should.Matchers
import ansercore.backend.Bundles._
import ansercore.backend.issue.IssueTestUtils.zero
import ansercore.frontend.FrontendParameters

class FrontendPcServiceSpec extends AnyFlatSpec with ChiselScalatestTester with Matchers {
  private def setPosition(p: FTQPtr, n: Int, offset: Int): Unit = {
    p.value.poke((n % p.entries).U)
    p.flag.poke((n >= p.entries).B)
  }

  behavior of "FrontendPcService"
  it should "register direct FTQ answers for parallel EXU and retirement queries" in {
    test(new FrontendPcService()) { d =>
      d.io.read.foreach { r => r.valid.poke(false.B); zero(r.ftqPtr); r.ftqOffset.poke(0.U) }
      d.io.bju.valid.poke(false.B); zero(d.io.bju.ftqPtr); d.io.bju.ftqOffset.poke(0.U)
      d.io.bju.isRvc.poke(false.B)
      d.io.retire.valid.poke(false.B); zero(d.io.retire.bits)
      zero(d.io.xretTarget)
      d.io.predQuery.foreach(q => zero(q.resp))

      for (i <- 0 until 3) {
        d.io.read(i).valid.poke(true.B)
        setPosition(d.io.read(i).ftqPtr, i, i + 1)
        d.io.read(i).ftqOffset.poke((i + 1).U)
        d.io.predQuery(i).req.ptr.value.expect(i.U)
        d.io.predQuery(i).req.offset.expect((i + 1).U)
        d.io.predQuery(i).resp.cfiPC.poke((BigInt(0x1000 + 4 * i) >> 1).U)
      }
      d.io.bju.valid.poke(true.B); setPosition(d.io.bju.ftqPtr, 3, 2); d.io.bju.ftqOffset.poke(2.U)
      d.io.predQuery(3).resp.cfiPC.poke((0x2000 >> 1).U)
      d.io.predQuery(3).resp.taken.poke(true.B)
      d.io.predQuery(3).resp.target.poke((0x3000 >> 1).U)

      d.io.retire.valid.poke(true.B); setPosition(d.io.retire.bits.ftqPtr, 4, 3)
      d.io.retire.bits.ftqOffset.poke(3.U); d.io.retire.bits.robIdx.poke(9.U)
      d.io.retire.bits.successor.poke(true.B); d.io.retire.bits.isRvc.poke(true.B)
      d.io.predQuery(4).resp.cfiPC.poke((0x4000 >> 1).U)
      d.io.predQuery(4).resp.taken.poke(false.B)

      d.clock.step()
      d.io.read(0).pc.expect(0x1000.U)
      d.io.read(1).pc.expect(0x1004.U)
      d.io.read(2).pc.expect(0x1008.U)
      d.io.bju.pc.expect(0x2000.U)
      d.io.bju.predictedTaken.expect(true.B)
      d.io.bju.predictedNext.expect(0x3000.U)
      d.io.response.valid.expect(true.B)
      d.io.response.bits.expect(0x4002.U)
      d.io.responseIsSequential.expect(true.B)
      d.io.xretTarget.valid.poke(true.B)
      d.io.xretTarget.bits.robIdx.poke(9.U)
      d.io.xretTarget.bits.target.poke("h0001000000001000".U)
      d.io.xretTargetConsumed.valid.expect(true.B)
      d.clock.step()
      d.io.response.bits.expect("h0001000000001000".U)
      d.io.responseIsSequential.expect(false.B)
      d.io.xretTarget.valid.poke(false.B)
      d.io.predQuery(4).resp.cfiPC.poke(((BigInt(1) << 47) - 1).U)
      d.clock.step()
      d.io.response.bits.expect((BigInt(1) << 48).U)
      d.io.responseIsSequential.expect(true.B)
      d.io.retire.valid.poke(false.B)
      d.io.xretTargetConsumed.valid.expect(false.B)
    }
  }

  it should "retain the query identity while the request is idle" in {
    test(new FrontendPcService()) { d =>
      d.io.read.foreach { r => r.valid.poke(false.B); zero(r.ftqPtr); r.ftqOffset.poke(0.U) }
      d.io.bju.valid.poke(false.B); zero(d.io.bju.ftqPtr); d.io.bju.ftqOffset.poke(0.U); d.io.bju.isRvc.poke(false.B)
      d.io.retire.valid.poke(false.B); zero(d.io.retire.bits); zero(d.io.xretTarget)
      d.io.predQuery.foreach(q => zero(q.resp))
      d.io.read(0).valid.poke(true.B); setPosition(d.io.read(0).ftqPtr, 7, 4); d.io.read(0).ftqOffset.poke(4.U)
      d.clock.step()
      d.io.read(0).valid.poke(false.B)
      d.io.predQuery(0).req.ptr.value.expect(7.U)
      d.io.predQuery(0).req.offset.expect(4.U)
    }
  }
}
