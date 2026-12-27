// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

package ansercore.backend.rob

import chisel3._
import chisel3.util._
import ansercore.backend.Bundles.BundleParams
import ansercore.backend.exu.csr.ExceptionCause
import ansercore.backend.rename.RenameRedirect

class RobExceptionGenIO(val params: BundleParams, val config: RobParams) extends Bundle {
  val redirect      = Input(Valid(new RenameRedirect(params)))
  val enq           = Input(Vec(config.renameWidth, Valid(new RobExceptionInfo(params))))
  val writeback     = Input(config.wbTopology.rawPorts(params))
  val retireBase    = Input(UInt(params.robIndexWidth.W))
  val retiredSlots  = Input(Vec(config.bankCount, Bool()))
  val out           = Output(Valid(new RobExceptionInfo(params)))
  val headWbEvent   = Output(Bool())
  val headFlushOnly = Output(Bool())
}

/** The commit buffer and the oldest event sample the same admission and completion edge. */
class RobExceptionGen(val params: BundleParams, val config: RobParams) extends Module {
  val io      = IO(new RobExceptionGenIO(params, config))
  val current = Wire(Valid(new RobExceptionInfo(params)))
  io.out := current

  private val wbCandidates = io.writeback
    .filter { wb =>
      val shape = wb.bits.shape
      shape.fault || shape.replay || shape.flush
    }
    .map { wb =>
      val event           = Wire(Valid(new RobExceptionInfo(params)))
      val sealedOperation = current.valid && current.bits.faultFinal && current.bits.robIdx === wb.bits.robIdx
      event.valid                 := wb.valid && !sealedOperation && (wb.bits.exceptionBits.orR || wb.bits.replayInst || wb.bits.flushPipe)
      event.bits.robIdx           := wb.bits.robIdx
      event.bits.robUopIdx        := wb.bits.robUopIdx
      event.bits.completionIdx    := wb.bits.completionIdx
      event.bits.faultFinal       := wb.bits.faultFinal
      event.bits.exceptionBits    := wb.bits.exceptionBits
      event.bits.trapValue        := wb.bits.trapValue
      event.bits.tvalIsPcRelative := false.B
      event.bits.replayInst       := wb.bits.replayInst
      event.bits.flushPipe        := wb.bits.flushPipe
      event
    }

  // The live head sees prepared writebacks. ROB checks new admissions separately, since
  // they cannot grant the flush-only exception to non-speculative issue until capture.
  private val headEvents = (Seq(current) ++ wbCandidates).map { event =>
    val hit = event.valid && event.bits.robIdx === io.retireBase
    (hit, hit && (event.bits.exceptionBits.orR || event.bits.replayInst))
  }
  io.headWbEvent := headEvents.tail.map(_._1).foldLeft(false.B)(_ || _)
  io.headFlushOnly := VecInit(headEvents.map(_._1)).asUInt.orR && !VecInit(headEvents.map(_._2)).asUInt.orR

  // Keep all same-entry contributors for the flags, but just one source for the wide payload.
  private case class Node(valid: Bool, idx: UInt, key: UInt, members: UInt, winner: UInt)
  private val candidates = Seq(current) ++ io.enq ++ wbCandidates
  private val base       = RobPtr.fromUInt(io.retireBase, config)
  private val redirect   = RobPtr.fromUInt(io.redirect.bits.robIdx, config)
  private val leaves     = candidates.zipWithIndex.map { case (event, i) =>
    val b        = event.bits
    val ptr      = RobPtr.fromUInt(b.robIdx, config)
    val retired  = ptr.flag === base.flag && ptr.row === base.row && io.retiredSlots(ptr.bank)
    val valid    = event.valid && !retired
    val source   = (BigInt(1) << i).U(candidates.size.W)
    // A replay/flush without an exception never displaces the first payload in a tie.
    val faultKey = Cat(ExceptionCause.rank(b.exceptionBits), b.robUopIdx, b.completionIdx)
    val key      = Cat(!b.exceptionBits.orR, Mux(b.exceptionBits.orR, faultKey, 0.U))
    when(event.valid) {
      val distance = b.robIdx - io.retireBase
      assert(retired === (distance < PopCount(io.retiredSlots)), "retired event outside the ROB prefix")
    }
    Node(valid, b.robIdx, key, Mux(valid, source, 0.U), source)
  }

  // Contiguous halves preserve source order even when the candidate count is odd.
  private def select(nodes: Seq[Node]): Node = {
    if (nodes.size == 1) nodes.head
    else {
      val (left, right) = nodes.splitAt(nodes.size / 2)
      val a             = select(left)
      val b             = select(right)
      val same          = b.idx === a.idx
      val older         = RobPtr.fromUInt(b.idx, config).isBefore(RobPtr.fromUInt(a.idx, config))
      val takeB         = b.valid && (!a.valid || older)
      val preferB       = takeB || (b.valid && same && b.key < a.key)
      Node(
        a.valid || b.valid,
        Mux(takeB, b.idx, a.idx),
        Mux(preferB, b.key, a.key),
        Mux(same, a.members | b.members, Mux(takeB, b.members, a.members)),
        Mux(preferB, b.winner, a.winner),
      )
    }
  }

  // Capture each half in parallel with the root decision. There is no extra retirement
  // cycle: valid, identity, membership and payload selection are sampled on the same edge.
  private val (left, right) = leaves.splitAt(leaves.size / 2)
  private val halves        = Seq(select(left), select(right))
  private val result        = select(halves)
  // A redirect only removes a suffix. Compute presence independently of the winner.
  private val survives      = leaves.map(n =>
    n.valid && !(io.redirect.valid && RobPtr.fromUInt(n.idx, config).needFlush(redirect, io.redirect.bits.flushItself))
  )
  private val present       = VecInit(survives).asUInt.orR
  current.valid       := RegNext(present, false.B)
  current.bits.robIdx := RegNext(result.idx)
  // Each half uses one wide one-hot mux, never a data mux per comparison level.
  // Invalid payload registers may hold stale data. Only a surviving member can be selected.
  private val payloads  = halves.map { half =>
    RegEnable(Mux1H(half.winner, candidates.map(_.bits)), half.valid)
  }
  private val rightWins = RegNext((result.winner >> left.size).orR, false.B)
  private val payload   = Mux(rightWins, payloads.last, payloads.head)
  current.bits.trapValue        := payload.trapValue
  current.bits.tvalIsPcRelative := payload.tvalIsPcRelative
  current.bits.robUopIdx        := payload.robUopIdx
  current.bits.completionIdx    := payload.completionIdx
  private val member                                       = Seq(
    RegNext(result.members(left.size - 1, 0).orR, false.B),
    RegNext((result.members >> left.size).orR, false.B),
  )
  private def merged(flag: RobExceptionInfo => Bool): Bool = {
    val mask = VecInit(candidates.map(e => flag(e.bits))).asUInt
    halves.zip(member).map { case (h, used) => used && RegNext((h.members & mask).orR) }.reduce(_ || _)
  }
  current.bits.exceptionBits := VecInit.tabulate(params.exceptionBits)(i => merged(_.exceptionBits(i))).asUInt
  current.bits.replayInst := merged(_.replayInst)
  current.bits.flushPipe  := merged(_.flushPipe)
  current.bits.faultFinal := merged(_.faultFinal)
  when(result.valid) {
    assert(PopCount(result.winner & result.members) === 1.U, "exception payload must belong to the oldest event")
    val killed =
      io.redirect.valid && RobPtr.fromUInt(result.idx, config).needFlush(redirect, io.redirect.bits.flushItself)
    assert(present === !killed, "redirect did not remove an exception suffix")
  }
  private val previousRedirect = RegNext(io.redirect)
  private val previousBase  = RegNext(base)
  private val previousSlots = RegNext(io.retiredSlots)
  when(current.valid) {
    val ptr = RobPtr.fromUInt(current.bits.robIdx, config)
    assert(
      !previousRedirect.valid || !ptr
        .needFlush(RobPtr.fromUInt(previousRedirect.bits.robIdx, config), previousRedirect.bits.flushItself),
      "cancelled exception reappeared",
    )
    assert(
      ptr.flag =/= previousBase.flag || ptr.row =/= previousBase.row || !previousSlots(ptr.bank),
      "retired exception reappeared",
    )
    assert(member.reduce(_ || _), "missing registered exception contributor")
    assert(Mux(rightWins, member.last, member.head), "stale registered exception payload")
  }
}
