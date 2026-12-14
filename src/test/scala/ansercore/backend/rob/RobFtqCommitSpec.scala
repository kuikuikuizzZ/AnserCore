package ansercore.backend.rob
import ansercore.BackendFetchAction

import chisel3._
import chiseltest._
import org.scalatest.flatspec.AnyFlatSpec
import org.scalatest.matchers.should.Matchers
import ansercore.backend.Bundles._
import ansercore.backend.issue.IssueTestUtils.zero

/** AnserCore protocol: cumulative retirement watermarks follow FTQ redirect updates. */
class RobFtqCommitSpec extends AnyFlatSpec with ChiselScalatestTester with Matchers {
  behavior of "RobFtqCommit"
  it should "retain a precise watermark until broadcast and release it exactly once" in {
    test(new RobFtqCommit) { d =>
      zero(d.io.retired); zero(d.io.redirect); d.io.defer.poke(false.B)
      d.io.retired.valid.poke(true.B); d.io.retired.bits.offset.poke(3.U)
      d.io.defer.poke(true.B); d.io.commit.valid.expect(false.B)
      d.clock.step(); d.io.retired.valid.poke(false.B)
      for (_ <- 0 until 5) { d.io.commit.valid.expect(false.B); d.clock.step() }
      d.io.redirect.valid.poke(true.B); d.io.redirect.bits.redirectPosition.offset.poke(3.U)
      d.io.commit.valid.expect(false.B); d.clock.step()
      d.io.redirect.valid.poke(false.B)
      d.io.commit.valid.expect(true.B); d.io.commit.bits.offset.expect(3.U)
      d.clock.step(); d.io.commit.valid.expect(false.B)
    }
  }
  it should "reissue only a genuinely retired prefix after replay and coalesce newer commits" in {
    test(new RobFtqCommit) { d =>
      zero(d.io.retired); zero(d.io.redirect); d.io.defer.poke(false.B)
      d.io.retired.valid.poke(true.B); d.io.retired.bits.offset.poke(1.U)
      d.io.commit.valid.expect(true.B); d.clock.step(); d.io.retired.valid.poke(false.B)
      d.io.redirect.valid.poke(true.B); d.io.redirect.bits.fetchAction.poke(BackendFetchAction.replayInst)
      d.io.redirect.bits.redirectPosition.offset.poke(3.U)
      d.io.commit.valid.expect(false.B); d.clock.step()
      // A second broadcast cannot consume the pending release before the update.
      d.io.commit.valid.expect(false.B); d.clock.step()
      d.io.redirect.valid.poke(false.B)
      d.io.commit.valid.expect(true.B); d.io.commit.bits.offset.expect(1.U)
      d.io.retired.valid.poke(true.B); d.io.retired.bits.ptr.value.poke(1.U)
      d.io.retired.bits.offset.poke(1.U)
      d.io.commit.bits.ptr.value.expect(1.U); d.clock.step()
      d.io.retired.valid.poke(false.B); d.io.commit.valid.expect(false.B)
      // An unretired fault in another block must never synthesize a commit.
      d.io.redirect.valid.poke(true.B); d.io.redirect.bits.fetchAction.poke(BackendFetchAction.useTarget)
      d.io.redirect.bits.redirectPosition.ptr.value.poke(2.U); d.clock.step()
      d.io.redirect.valid.poke(false.B); d.io.commit.valid.expect(false.B)
    }
  }
}
