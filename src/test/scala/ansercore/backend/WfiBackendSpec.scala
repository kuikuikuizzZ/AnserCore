package ansercore.backend

import chisel3._
import chiseltest._
import chiseltest.simulator.VerilatorBackendAnnotation
import org.scalatest.flatspec.AnyFlatSpec
import org.scalatest.matchers.should.Matchers
import ansercore.backend.issue.IssueTestUtils.zero

/** ISA: manual/riscv-spec.html#wfi and #norm:wfi_mepc_val; WFI is the only live instruction. */
class WfiBackendSpec extends AnyFlatSpec with ChiselScalatestTester with Matchers {
  private def addi(rd:      Int, value: Int): BigInt = (BigInt(value & 0xfff) << 20) | (rd << 7) | 0x13
  private def csrw(address: Int, rs:    Int): BigInt = (BigInt(address) << 20) | (rs << 15) | (1 << 12) | 0x73
  private val wfi                                    = BigInt("10500073", 16)

  behavior of "WFI precise wake boundary"
  it should "wake with no successor, commit WFI once, and trap at its architectural successor" in {
    test(new Backend()).withAnnotations(Seq(VerilatorBackendAnnotation)) { d =>
      for (globalEnabled <- Seq(false, true)) {
        val ftq = new FtqTestDriver(d.io.frontend.predQuery, d.io.frontend.redirect, d.clock)
        d.io.frontend.fromIFU.foreach { in => in.valid.poke(false.B); zero(in.bits) }
        zero(d.io.platform)
        zero(d.io.mem.feedback); zero(d.io.mem.loadWakeup); zero(d.io.mem.loadCancel)
        zero(d.io.mem.loadResult); zero(d.io.mem.completion); zero(d.io.mem.release)
        d.io.mem.commit.mmioBusy.poke(false.B); d.io.mem.request.foreach(_.ready.poke(false.B))
        d.io.mem.nonSpecRequest.valid.poke(false.B); zero(d.io.mem.nonSpecRequest.bits); zero(d.io.mem.nonSpecDone)
        d.io.mem.maintenanceResponse.valid.poke(false.B); zero(d.io.mem.maintenanceResponse.bits)
        d.io.mem.maintenanceRequest.ready.poke(false.B)
        d.reset.poke(true.B); ftq.step(2); d.reset.poke(false.B); ftq.step(4)

        val program   = Vector(
          addi(1, 0x400),
          csrw(0x305, 1),
          addi(1, 0x80),
          csrw(0x304, 1),
          addi(1, if (globalEnabled) 8 else 0),
          csrw(0x300, 1),
        )
        var pc        = 0x1000
        for (instruction <- program) {
          d.io.frontend.fromIFU(0).valid.poke(true.B)
          d.io.frontend.fromIFU(0).bits.inst.poke(instruction.U)
          ftq.anchor(d.io.frontend.fromIFU(0).bits, pc)
          var wait = 0
          while (!d.io.frontend.fromIFU(0).ready.peek().litToBoolean && wait < 100) { ftq.step(); wait += 1 }
          wait should be < 100
          ftq.step(); d.io.frontend.fromIFU(0).valid.poke(false.B)
          wait = 0
          while (
            (d.io.debug.csr.machine.minstret.peek().litValue < (pc - 0x1000) / 4 + 1 ||
              d.io.debug.rob.recovering.peek().litToBoolean) && wait < 100
          ) { ftq.step(); wait += 1 }
          wait should be < 100
          // Let any accepted retirement redirect reach the frontend before refilling.
          ftq.step(12)
          pc += 4
        }
        d.io.frontend.fromIFU(0).bits.inst.poke(wfi.U)
        ftq.anchor(d.io.frontend.fromIFU(0).bits, pc)
        d.io.frontend.fromIFU(0).valid.poke(true.B)
        var readyWait = 0
        while (!d.io.frontend.fromIFU(0).ready.peek().litToBoolean && readyWait < 100) { ftq.step(); readyWait += 1 }
        readyWait should be < 100
        ftq.step(); d.io.frontend.fromIFU(0).valid.poke(false.B)
        var cycles    = 0
        while (
          (!d.io.debug.rob.head.valid.peek().litToBoolean || !d.io.debug.rob.head.isWfi.peek().litToBoolean ||
            d.io.debug.rob.occupancy.peek().litValue != 1) && cycles < 100
        ) { ftq.step(); cycles += 1 }
        withClue(
          s"headValid=${d.io.debug.rob.head.valid.peek().litValue}, headWfi=${d.io.debug.rob.head.isWfi.peek().litValue}, occupancy=${d.io.debug.rob.occupancy.peek().litValue}, mtvec=${d.io.debug.csr.machine.mtvec.peek().litValue}: "
        ) {
          cycles should be < 100
        }
        d.io.debug.rob.occupancy.expect(1.U)
        for (_ <- 0 until 8) {
          withClue(
            s"WFI wait: global=$globalEnabled retired=${d.io.debug.csr.machine.minstret.peek().litValue} cause=${d.io.debug.csr.machine.mcause.peek().litValue} tval=${d.io.debug.csr.machine.mtval.peek().litValue} redirect=${d.io.frontend.redirect.valid.peek().litValue}: "
          ) {
            d.io.debug.rob.occupancy.expect(1.U)
            d.io.debug.robCommits.commitValid.foreach(_.expect(false.B))
          }
          ftq.step()
        }
        d.io.debug.rob.occupancy.expect(1.U)
        d.io.debug.robCommits.commitValid.foreach(_.expect(false.B))

        d.io.platform.mtip.poke(true.B)
        cycles = 0
        if (!globalEnabled) {
          // ISA #norm:wfi_unaffected_conditions: local enable wakes even with MIE=0.
          while (d.io.debug.csr.machine.minstret.peek().litValue != 7 && cycles < 100) {
            d.io.frontend.redirect.valid.expect(false.B); ftq.step(); cycles += 1
          }
          cycles should be < 100
          d.io.debug.rob.occupancy.expect(0.U)
          for (_ <- 0 until 12) { d.io.frontend.redirect.valid.expect(false.B); ftq.step() }
        } else {
          while (!d.io.frontend.redirect.valid.peek().litToBoolean && cycles < 100) { ftq.step(); cycles += 1 }
          cycles should be < 100
          d.io.debug.csr.machine.mepc.expect((pc + 4).U)
          d.io.debug.csr.machine.mcause.expect(((BigInt(1) << 63) | 7).U)
          d.io.frontend.redirect.bits.target.expect((0x400 >> 1).U)
          d.io.frontend.redirect.bits.fetchAction.expect(ansercore.BackendFetchAction.useTarget)
          d.io.debug.redirectIsInterrupt.expect(true.B)
          d.io.debug.csr.machine.minstret.expect(7.U)
          d.io.debug.rob.occupancy.expect(0.U)
          ftq.step(3)
        }
      }
    }
  }
}
