package ansercore.backend.decode

import chisel3._
import chiseltest._
import org.scalatest.flatspec.AnyFlatSpec
import org.scalatest.matchers.should.Matchers
import ansercore.frontend.FrontendExcept
import ansercore.backend.issue.IssueTestUtils.zero

/** AnserCore packet contract; decode turns the shared packet into backend execution metadata. */
class InstPacketSpec extends AnyFlatSpec with ChiselScalatestTester with Matchers {
  it should "decode end-halfword packets and normalize only compressed instruction padding" in {
    test(new DecodeGroup()) { d =>
      zero(d.io.fromCsr); d.io.accept.poke(false.B)
      d.io.in.foreach { in => in.valid.poke(false.B); zero(in.bits) }
      val packet  = d.io.in(0)
      val decoded = d.io.out(0)
      packet.valid.poke(true.B)
      packet.bits.inst.poke("hfeed0001".U)
      packet.bits.ftqPtr.flag.poke(true.B); packet.bits.ftqPtr.value.poke(17.U)
      packet.bits.endOffset.poke(0.U); packet.bits.isLastInFetchBlock.poke(true.B)
      packet.bits.except.poke(FrontendExcept.pageFault)
      packet.ready.expect(false.B)
      decoded.instr.expect(1.U)
      decoded.ftqPtr.flag.expect(true.B); decoded.ftqPtr.value.expect(17.U)
      decoded.ftqOffset.expect(0.U); decoded.commitFtqOffset.expect(0.U)
      decoded.isLastInFtqEntry.expect(true.B)
      decoded.fetchFaultSecondHalf.expect(false.B)
      (decoded.exceptionBits.peek().litValue & (BigInt(1) << DecodeExceptionBits.fetchPageFault)) should not be BigInt(
        0
      )
      packet.bits.inst.poke("hfeed0013".U); packet.bits.except.poke(FrontendExcept.accessFault)
      decoded.instr.expect("hfeed0013".U)
      decoded.fetchFaultSecondHalf.expect(true.B)
      (decoded.exceptionBits.peek().litValue & (BigInt(
        1
      ) << DecodeExceptionBits.fetchAccessFault)) should not be BigInt(0)
      packet.bits.endOffset.poke(1.U); decoded.fetchFaultSecondHalf.expect(false.B)
      packet.bits.except.poke(FrontendExcept.none); packet.bits.endOffset.poke(0.U)
      decoded.fetchFaultSecondHalf.expect(false.B)
      d.io.accept.poke(true.B); d.io.in.foreach(_.ready.expect(true.B)); d.clock.step()
    }
  }
}
