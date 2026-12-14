package ansercore.backend

import chisel3._
import chiseltest._
import chiseltest.simulator.VerilatorBackendAnnotation
import org.scalatest.flatspec.AnyFlatSpec
import org.scalatest.matchers.should.Matchers
import ansercore.backend.issue.IssueTestUtils.zero

/** Real CSR instructions traverse Decode, Rename, Issue, DataPath, CSR, WB and ROB. */
class CsrBackendSpec extends AnyFlatSpec with ChiselScalatestTester with Matchers {
  behavior of "Backend CSR/interrupt execution"
  it should "trap immediately after MRET and return once without retiring the younger instruction" in {
    test(new Backend()).withAnnotations(Seq(VerilatorBackendAnnotation)) { d =>
      val ftq                                                          = new FtqTestDriver(d.io.frontend.predQuery, d.io.frontend.redirect, d.clock)
      d.io.frontend.fromIFU.foreach { x => x.valid.poke(false.B); zero(x.bits) }
      zero(d.io.platform); zero(d.io.mem.feedback); zero(d.io.mem.loadWakeup); zero(d.io.mem.loadCancel)
      zero(d.io.mem.loadResult); zero(d.io.mem.completion); zero(d.io.mem.release)
      d.io.mem.commit.mmioBusy.poke(false.B); d.io.mem.request.foreach(_.ready.poke(false.B))
      d.io.mem.nonSpecRequest.valid.poke(false.B); zero(d.io.mem.nonSpecRequest.bits); zero(d.io.mem.nonSpecDone)
      d.io.mem.maintenanceResponse.valid.poke(false.B); zero(d.io.mem.maintenanceResponse.bits)
      d.io.mem.maintenanceRequest.ready.poke(false.B)
      d.reset.poke(true.B); ftq.step(2); d.reset.poke(false.B); ftq.step(4)
      def addi(rd: Int, value: Int): BigInt                            = (BigInt(value & 0xfff) << 20) | (rd << 7) | 0x13
      def csr(addr: Int, rs: Int, rd: Int = 0, funct: Int = 1): BigInt =
        (BigInt(addr) << 20) | (rs << 15) | (funct << 12) | (rd << 7) | 0x73
      var retiredTotal                                                 = 0
      def execute(
        instruction:    BigInt,
        pc:             Int,
        expectedTarget: Option[Int] = None,
        interrupt:      Boolean     = false,
        younger:        Boolean     = false,
      ): Unit                                                          = {
        d.io.frontend.fromIFU.foreach(_.valid.poke(false.B))
        zero(d.io.frontend.fromIFU(0).bits)
        d.io.frontend.fromIFU(0).bits.inst.poke(instruction.U);
        ftq.anchor(d.io.frontend.fromIFU(0).bits, pc)
        d.io.frontend.fromIFU(0).valid.poke(true.B)
        if (younger) {
          zero(d.io.frontend.fromIFU(1).bits); d.io.frontend.fromIFU(1).valid.poke(true.B)
          d.io.frontend.fromIFU(1).bits.inst.poke(addi(5, 99).U);
          ftq.anchor(d.io.frontend.fromIFU(1).bits, pc + 4)
        }
        var n         = 0
        while (!d.io.frontend.fromIFU(0).ready.peek().litToBoolean && n < 100) { ftq.step(); n += 1 }
        n should be < 100
        ftq.step(); d.io.frontend.fromIFU.foreach(_.valid.poke(false.B))
        var retired   = 0
        var redirects = 0
        var cycles    = 0
        while (
          (retired == 0 || d.io.debug.rob.recovering.peek().litToBoolean ||
            d.io.debug.rob.occupancy.peek().litValue != 0 || cycles < 3) && cycles < 200
        ) {
          for (
            (valid, info) <- d.io.debug.robCommits.commitValid.zip(d.io.debug.robCommits.info)
            if valid.peek().litToBoolean
          ) retired += info.retireCount.peek().litValue.toInt
          if (d.io.frontend.redirect.valid.peek().litToBoolean) {
            redirects += 1
            expectedTarget should not be empty
            d.io.frontend.redirect.bits.target.expect(((expectedTarget.get) >> 1).U)
            d.io.debug.redirectIsInterrupt.expect(interrupt.B)
          }
          ftq.step(); cycles += 1
        }
        cycles should be < 200
        retired shouldBe 1
        redirects shouldBe expectedTarget.size
        retiredTotal += retired
      }
      execute(addi(1, 0x400), 0x1000)
      execute(csr(0x305, 1), 0x1004)
      execute(addi(1, 128), 0x1008)
      execute(csr(0x304, 1), 0x100c)
      execute(csr(0x300, 1), 0x1010, Some(0x1014)) // MPIE=1, MIE=0, MPP=U
      execute(addi(1, 0x700), 0x1014)
      execute(csr(0x341, 1), 0x1018)
      d.io.platform.mtip.poke(true.B)
      execute(BigInt("30200073", 16), 0x101c, Some(0x400), interrupt = true, younger = true)
      d.io.debug.csr.machine.mepc.expect(0x700.U)
      d.io.debug.csr.machine.mcause.expect(((BigInt(1) << 63) | 7).U)
      d.io.debug.csr.privilege.expect(3.U)
      d.io.platform.mtip.poke(false.B)
      execute(csr(0x341, 0, 2, 2), 0x400) // csrrs x2,mepc,x0
      execute(csr(0x340, 2), 0x404)       // verify WB -> PRF -> CSR operand
      d.io.debug.csr.machine.mscratch.expect(0x700.U)
      execute(BigInt("30200073", 16), 0x408, Some(0x700))
      d.io.debug.csr.privilege.expect(0.U)
      d.io.debug.csr.machine.minstret.expect(retiredTotal.U)
    }
  }
}
