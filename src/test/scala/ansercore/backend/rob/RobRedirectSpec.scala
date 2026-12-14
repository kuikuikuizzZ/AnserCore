package ansercore.backend.rob

import chisel3._
import chiseltest._
import org.scalatest.flatspec.AnyFlatSpec
import org.scalatest.matchers.should.Matchers
import ansercore.BackendFetchAction
import ansercore.backend.Bundles.BundleParams
import ansercore.backend.issue.IssueTestUtils.zero

/** AnserCore protocol: shared frontend and internal recovery broadcasts have the same owner and cycle. */
class RobRedirectSpec extends AnyFlatSpec with ChiselScalatestTester with Matchers {
  private val p                          = BundleParams()
  private def init(d: RobRedirect): Unit = {
    zero(d.io.rob); zero(d.io.branches); zero(d.io.head); zero(d.io.tail)
    d.io.tail.value.poke(8.U); d.io.preciseBoundaryPending.poke(false.B)
  }
  it should "broadcast shared actions, halfword targets and internal recovery metadata together" in {
    test(new RobRedirect(p, RobParams.from(p), 1)) { d =>
      init(d)
      for (action <- Seq(BackendFetchAction.replayInst, BackendFetchAction.nextInst, BackendFetchAction.useTarget)) {
        d.io.rob.valid.poke(true.B); d.io.rob.bits.ftqValid.poke(true.B)
        d.io.rob.bits.robIdx.poke(4.U); d.io.rob.bits.flushItself.poke(true.B)
        d.io.rob.bits.ftqPtr.flag.poke(true.B); d.io.rob.bits.ftqPtr.value.poke(31.U)
        d.io.rob.bits.ftqOffset.poke(11.U); d.io.rob.bits.target.poke(0x8002.U)
        d.io.rob.bits.fetchAction.poke(action);
        d.io.rob.bits.isInterrupt.poke((action == BackendFetchAction.useTarget).B)
        d.io.out.valid.expect(false.B); d.io.control.valid.expect(false.B)
        d.io.robAccepted.expect(true.B); d.clock.step(); d.io.rob.valid.poke(false.B)
        d.io.out.valid.expect(true.B); d.io.control.valid.expect(true.B)
        d.io.out.bits.target.expect(0x4001.U); d.io.out.bits.fetchAction.expect(action)
        d.io.out.bits.redirectPosition.ptr.flag.expect(true.B)
        d.io.out.bits.redirectPosition.ptr.value.expect(31.U)
        d.io.out.bits.redirectPosition.offset.expect(11.U)
        d.io.out.bits.mispredict.expect(false.B)
        d.io.isInterrupt.expect((action == BackendFetchAction.useTarget).B)
        d.io.control.bits.robIdx.expect(4.U); d.io.control.bits.flushItself.expect(true.B)
        d.clock.step(); d.io.out.valid.expect(false.B); d.io.control.valid.expect(false.B)
      }
      for (taken <- Seq(false, true)) {
        d.io.branches(0).valid.poke(true.B); d.io.branches(0).bits.robIdx.poke(2.U)
        d.io.branches(0).bits.taken.poke(taken.B); d.io.branches(0).bits.target.poke(0x9000.U)
        d.clock.step(); d.io.branches(0).valid.poke(false.B)
        d.io.out.bits.fetchAction.expect(if (taken) BackendFetchAction.useTarget else BackendFetchAction.nextInst)
        d.io.out.bits.mispredict.expect(true.B); d.io.control.bits.flushItself.expect(false.B)
        d.clock.step()
      }
    }
  }
  for (
    (name, target, action) <- Seq(
                                ("wide sequential", BigInt(1) << 48, 1),
                                ("wide target", BigInt(1) << 48, 2),
                                ("odd target", BigInt(0x1001), 2),
                                ("unsupported wait", BigInt(0x1000), 3),
                              )
  ) {
    it should s"reject $name before narrowing the selected target" in {
      assertThrows[ChiselAssertionError] {
        test(new RobRedirect(p, RobParams.from(p), 1)) { d =>
          init(d)
          d.io.rob.valid.poke(true.B); d.io.rob.bits.ftqValid.poke(true.B)
          d.io.rob.bits.target.poke(target.U)
          d.io.rob.bits.fetchAction.poke(
            Seq(
              BackendFetchAction.replayInst,
              BackendFetchAction.nextInst,
              BackendFetchAction.useTarget,
              BackendFetchAction.waitForResume,
            )(action)
          )
          d.clock.step()
        }
      }
    }
  }
}
