// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

package ansercore.backend.rob

import chisel3._
import chisel3.util._
import ansercore.backend.Bundles._
import ansercore.backend.rename.RabCommitIO
import ansercore.utils.{CircularQueuePtr, CircularQueuePtrHelper}

/** Position in the destination-mapping FIFO, not a ROB instruction index. */
class RabPtr(size: Int) extends CircularQueuePtr[RabPtr](size) {
  override protected def newPtr: RabPtr = new RabPtr(entries)
}

class RobRabIO(val params: BundleParams, val config: RobParams) extends Bundle {
  val enq          = Input(Vec(config.renameWidth, Valid(new ansercore.backend.dispatch.RobAdmission(params))))
  val demand       = Input(UInt(config.enqueueCountWidth.W))
  val commitSize   = Input(UInt(config.rabCommitCountWidth.W))
  val redirect     = Input(Bool())
  val recovering   = Input(Bool())
  val startWalk    = Input(Valid(new RabPtr(config.rabSize)))
  val walkSize     = Input(UInt(config.rabWalkCountWidth.W))
  val walkLast     = Input(Bool())
  val replayPermit = Input(Bool())
  val finish       = Input(Bool())
  val canAccept    = Output(Bool())
  val commitEnd    = Output(Bool())
  val walkWillEnd  = Output(Bool())
  val walkEnd      = Output(Bool())
  val enqPtr       = Output(new RabPtr(config.rabSize))
  val deqPtr       = Output(new RabPtr(config.rabSize))
  val occupancy    = Output(UInt(config.rabPtrWidth.W))
  val pending      = Output(UInt(config.rabPtrWidth.W))
  val rabCommits   = Output(new RabCommitIO(params))
}

/** Destination FIFO. ROB retirement grants credits; RAB retirement consumes up to four. */
class RobRab(val params: BundleParams, val config: RobParams) extends Module {
  val io           = IO(new RobRabIO(params, config))
  val entries      = Reg(Vec(config.rabSize, chiselTypeOf(io.rabCommits.info.head)))
  val enqPtr       = RegInit(0.U.asTypeOf(new RabPtr(config.rabSize)))
  val deqPtr       = RegInit(0.U.asTypeOf(new RabPtr(config.rabSize)))
  val commitBudget = RegInit(0.U(config.rabPtrWidth.W))
  val walkPtr      = RegInit(0.U.asTypeOf(new RabPtr(config.rabSize)))
  val walkBudget   = RegInit(0.U(config.rabPtrWidth.W))
  val walking      = RegInit(false.B)
  val lastSeen     = RegInit(false.B)

  val allocate      = io.enq.map(r => r.valid && r.bits.needWriteRf)
  val allocateCount = PopCount(allocate)
  for (lane <- 0 until config.renameWidth) {
    when(allocate(lane)) {
      val slot = (enqPtr + PopCount(allocate.take(lane))).value
      val req  = io.enq(lane).bits
      entries(slot).ldest  := req.logicalDest
      entries(slot).pdest  := req.pdest
      entries(slot).rfWen  := req.intWen
      entries(slot).fpWen  := req.fpWen
      entries(slot).isMove := req.eliminatedMove
    }
  }

  val commitCount =
    Mux(walking || io.redirect, 0.U, Mux(commitBudget > config.rabCommitWidth.U, config.rabCommitWidth.U, commitBudget))
  // New scan credits are registered even before the restore acknowledgement. Only credits
  // present at the start of this cycle can reach the shared rename write ports.
  val maySend     = walking && io.replayPermit && !io.redirect
  val walkCount   =
    Mux(!maySend, 0.U, Mux(walkBudget > config.rabCommitWidth.U, config.rabCommitWidth.U, walkBudget))
  val budgetNext  = (walkBudget +& io.walkSize) - walkCount
  io.walkWillEnd         := maySend && lastSeen && walkBudget <= config.rabCommitWidth.U
  io.rabCommits          := 0.U.asTypeOf(io.rabCommits)
  io.rabCommits.isCommit := !walking && !io.redirect && commitCount.orR
  io.rabCommits.isWalk   := maySend
  for (lane <- 0 until config.rabCommitWidth) {
    io.rabCommits.commitValid(lane) := lane.U < commitCount
    io.rabCommits.walkValid(lane)   := lane.U < walkCount
    io.rabCommits.info(lane)        := entries((Mux(walking, walkPtr, deqPtr) + lane.U).value)
  }

  enqPtr       := enqPtr + allocateCount
  deqPtr       := deqPtr + commitCount
  commitBudget := commitBudget + io.commitSize - commitCount
  when(io.redirect) {
    walking    := false.B
    lastSeen   := false.B
    walkBudget := 0.U
  }.elsewhen(io.startWalk.valid) {
    assert(commitBudget === 0.U, "RAB restore before all committed mappings were applied")
    walking    := true.B
    walkPtr    := io.startWalk.bits
    walkBudget := 0.U
    lastSeen   := false.B
  }.elsewhen(walking) {
    walkPtr    := walkPtr + walkCount
    walkBudget := budgetNext
    assert(walkCount <= walkBudget, "RAB replay budget underflow")
    assert(
      budgetNext <= CircularQueuePtrHelper.distanceBetween(enqPtr, walkPtr + walkCount),
      "RAB replay exceeds remaining destinations",
    )
    when(lastSeen)(assert(!io.walkSize.orR && !io.walkLast, "ROB scan continued past its final beat"))
    when(io.walkLast)(lastSeen := true.B)
    when(io.finish) {
      assert(io.walkEnd, "RAB truncated before replay finished")
      enqPtr  := walkPtr
      walking := false.B
    }
  }

  val occupancy = CircularQueuePtrHelper.distanceBetween(enqPtr, deqPtr)
  io.canAccept := !io.recovering && occupancy +& io.demand <= (config.rabSize - config.rabDispatchReserve).U
  io.commitEnd := commitBudget === 0.U && !io.commitSize.orR
  // Confirmation deliberately revokes replayPermit while keeping this condition visible.
  io.walkEnd   := walking && lastSeen && walkBudget === 0.U
  io.enqPtr    := enqPtr
  io.deqPtr    := deqPtr
  io.occupancy := occupancy
  io.pending   := commitBudget
  assert(occupancy <= config.rabSize.U, "RAB overflow")
  assert(commitBudget <= occupancy, "RAB commit budget exceeds allocated destinations")
  when(io.recovering)(assert(!allocateCount.orR, "RAB allocation during recovery"))
}
