package ansercore.backend.datapath

import chisel3._
import chisel3.util._
import chiseltest._
import org.scalatest.flatspec.AnyFlatSpec
import org.scalatest.matchers.should.Matchers
import ansercore.backend.Bundles._
import ansercore.backend.issue.IssueTestUtils.zero
import ansercore.utils._

private class AddressProbe extends Module {
  val io     = IO(new Bundle {
    val in        = Input(UInt(64.W))
    val expanded  = Output(UInt(64.W))
    val compact   = Output(UInt(48.W))
    val fits      = Output(Bool())
    val bareFault = Output(Bool())
    val sv39Fault = Output(Bool())
    val sv48Fault = Output(Bool())
  })
  val packed = AnsAddress.pack(io.in)
  io.expanded  := packed.expand; io.compact := packed.asUInt
  io.fits      := AnsAddress.canPack(io.in)
  io.bareFault := AnsAddress.bareFault(io.in)
  io.sv39Fault := AnsAddress.pageFault(io.in, 39)
  io.sv48Fault := AnsAddress.pageFault(io.in, 48)
}

class AddressSpec extends AnyFlatSpec with ChiselScalatestTester with Matchers {
  it should "retain distinct Bare and signed virtual addresses in 48 storage bits" in {
    test(new AddressProbe) { d =>
      val valid  = Seq("0000800000001000", "ffff800000001000", "0000000000000000", "fffffffffffffffe")
      for (s <- valid) {
        val pc = BigInt(s, 16); d.io.in.poke(pc.U); d.io.fits.expect(true.B); d.io.expanded.expect(pc.U)
      }
      d.io.in.poke(BigInt("0000800000001000", 16).U)
      d.io.bareFault.expect(false.B); d.io.sv48Fault.expect(true.B)
      val bare   = d.io.compact.peek().litValue
      d.io.in.poke(BigInt("ffff800000001000", 16).U)
      d.io.bareFault.expect(true.B); d.io.sv48Fault.expect(false.B)
      d.io.compact.peek().litValue should not be bare
      for (s <- Seq("0001000000001000", "0000000000001001")) {
        d.io.in.poke(BigInt(s, 16).U); d.io.fits.expect(false.B)
      }
      val random = new scala.util.Random(48)
      for (_ <- 0 until 100) {
        val low = BigInt(48, random) & ~BigInt(1)
        val pc  = if (random.nextBoolean()) low else low | (BigInt(0xffff) << 48)
        d.io.in.poke(pc.U); d.io.expanded.expect(pc.U)
      }
    }
  }
}
