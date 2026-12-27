// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

package ansercore.backend.rob

import chisel3._
import chisel3.util._
import ansercore.backend.Bundles._
import ansercore.backend.datapath._

/** Scalar ROB: ordered retirement and phased recovery of speculative rename state. */
class Rob(
  val params:            BundleParams          = BundleParams(),
  val writebackPorts:    Int                   = 1,
  val writebackTopology: Option[RobWbTopology] = None,
) extends Module {
  private val config = RobParams.from(params, writebackPorts, writebackTopology)
  val io             = IO(new RobIO(params, config))
  val enqPtr         = Module(new RobEnqPtr(config))
  val banks          = Seq.tabulate(config.bankCount)(i => Module(new RobBank(params, config, i)))
  val commit         = Module(new RobCommit(params, config))
  val commitBuffer   = Module(new RobCommitBuffer(params, config))
  val exceptionGen   = Module(new RobExceptionGen(params, config))
  val boundary       = Module(new RobBoundary(params))
  val rab            = Module(new RobRab(params, config))

  // Keep eight-lane destination and architectural counts to three adder levels.
  private def sumCounts(values: Seq[UInt]): UInt = {
    if (values.size == 1) values.head
    else {
      val (left, right) = values.splitAt(values.size / 2)
      sumCounts(left) +& sumCounts(right)
    }
  }

  val boundaryPcPending = RegInit(false.B)

  // Drain already retired destinations, then overlap ROB scanning with the rename restore.
  val idle :: drain :: recover :: Nil = Enum(3)
  val recoveryState                   = RegInit(idle)
  val redirectBroadcastPending        = RegInit(false.B)
  val retainedTail                    = RegInit(0.U.asTypeOf(new RobPtr(config)))
  val walkPtr                         = RegInit(0.U.asTypeOf(new RobPtr(config)))
  val restoreOutstanding              = RegInit(false.B)
  val restoreSeen                     = RegInit(false.B)
  val scanDone                        = RegInit(false.B)
  val finishPending                   = RegInit(false.B)

  val redirect   = io.redirectIn.valid
  val recovering = recoveryState =/= idle || redirect || redirectBroadcastPending
  io.recovering := recovering || boundary.io.boundaryProtectionActive

  // The snapshot directory registered its selection on the broadcast edge. Both FIFOs and
  // Rename sample the same selection here; the fallback RAB head includes the entire drain.
  // Drain blocks new retirement. Only credits registered before this cycle can remain.
  val startRecovery = recoveryState === drain && !redirect && !rab.io.pending.orR && io.commitSafeNext
  val snapshot      = io.snapshotRestore
  val robBase       = Mux(snapshot.valid, snapshot.bits.robPtr, commit.io.deqPtr)
  io.restore             := startRecovery
  rab.io.startWalk.valid := startRecovery
  rab.io.startWalk.bits  := Mux(snapshot.valid, snapshot.bits.rabPtr, rab.io.deqPtr)

  val active     = recoveryState === recover && !redirect
  val restoreAck = active && restoreOutstanding && io.restoreDone
  rab.io.replayPermit := active && (restoreSeen || restoreAck) && !finishPending

  // Each seek supplies the next cycle's live bank reads, including the row across a wrap.
  // A zero-length interval still reports one empty final beat.
  val scanFire      = active && !scanDone
  val walkRemaining = (retainedTail.toUInt - walkPtr.toUInt)(config.ptrWidth - 1, 0)
  val walkCount     = Mux(walkRemaining > config.walkWidth.U, config.walkWidth.U, walkRemaining)
  val lastScan      = scanFire && walkRemaining <= config.walkWidth.U
  val nextWalkPtr   = walkPtr + walkCount
  commitBuffer.io.head       := commit.io.deqPtr
  commitBuffer.io.recovering := recovering
  commitBuffer.io.retired    := commit.io.retiredSlots
  commitBuffer.io.seek.valid := startRecovery || (scanFire && !lastScan)
  commitBuffer.io.seek.bits  := Mux(startRecovery, robBase, nextWalkPtr)
  rab.io.walkLast            := lastScan

  // Confirm after the final send: RAB truncates at the advanced pointer, the last RAT
  // write lands on this edge, and the shared read port must be back at the retirement head.
  val head            = commit.io.deqPtr
  val consumedPrefix  = VecInit((0 until config.bankCount).map(i => i.U < head.bank))
  val commitHeadReady = commitBuffer.io.valid && commitBuffer.io.lineTag === Cat(head.flag, head.row) &&
    commitBuffer.io.consumed.asUInt === consumedPrefix.asUInt
  val finish          = active && finishPending && restoreSeen && scanDone &&
    rab.io.walkEnd && io.replayIdle && commitHeadReady
  rab.io.finish := finish
  when(recoveryState === drain) {
    assert(!commit.io.retiredSlots.asUInt.orR && !rab.io.commitSize.orR, "new retirement during drain")
    assert(rab.io.commitEnd === !rab.io.pending.orR, "RAB drain budget mismatch")
  }
  when(active) {
    assert(io.replayIdle === io.replaySafeNext, "replay status changed during recovery")
  }
  assert(!(startRecovery && finish), "restore and finish must be mutually exclusive")
  when(finish) {
    assert(!restoreOutstanding && !rab.io.pending.orR && !rab.io.rabCommits.isWalk, "unfinished RAB recovery")
    assert(io.commitSafeNext && io.replaySafeNext, "rename updates still pending at recovery completion")
  }

  when(boundary.io.flush.valid && io.flushAccepted)(redirectBroadcastPending := true.B)
  when(redirect) {
    redirectBroadcastPending := false.B
    retainedTail             := RobPtr.fromUInt(io.redirectIn.bits.robIdx, config) +
      Mux(io.redirectIn.bits.flushItself, 0.U, 1.U)
  }
  when(redirect || finish) {
    recoveryState      := Mux(redirect, drain, idle)
    restoreOutstanding := false.B
    restoreSeen        := false.B
    scanDone           := false.B
    finishPending      := false.B
  }.elsewhen(startRecovery) {
    recoveryState      := recover
    restoreOutstanding := true.B
    walkPtr            := robBase
  }.elsewhen(active) {
    when(restoreAck) {
      restoreOutstanding := false.B
      restoreSeen        := true.B
    }
    when(scanFire) {
      walkPtr  := nextWalkPtr
      scanDone := lastScan
    }
    when(rab.io.walkWillEnd)(finishPending := true.B)
  }

  enqPtr.io.needAlloc         := io.enq.needAlloc
  enqPtr.io.deqPtr            := commit.io.deqPtr
  enqPtr.io.deqCount          := commit.io.deqCount
  enqPtr.io.rewind.valid      := io.redirectIn.valid
  enqPtr.io.rewind.bits       := RobPtr.fromUInt(io.redirectIn.bits.robIdx, config) +
    Mux(io.redirectIn.bits.flushItself, 0.U, 1.U)
  enqPtr.io.blocked           := recovering || boundaryPcPending || boundary.io.boundaryProtectionActive || !rab.io.canAccept || banks
    .map(_.io.hasBlockBackward)
    .reduce(_ || _)
  io.enq.canAcceptForDispatch := enqPtr.io.canAcceptForDispatch
  io.enq.isEmpty              := enqPtr.io.isEmpty

  val accepted     = io.enq.req.map(r => r.valid && io.enq.canAcceptForDispatch)
  val pointers     = io.enq.req.map(r => RobPtr.fromUInt(r.bits.robIdx, config))
  for (lane <- 0 until config.renameWidth) {
    val req = io.enq.req(lane).bits
    when(accepted(lane)) {
      when(req.hasException || req.replayInst || req.commitSelfFlush || req.isControlFlow || req.isWfi) {
        assert(
          req.group.retireCount === 1.U,
          "precise event/control instruction must have a singleton architectural group",
        )
      }
    }
  }
  val wbPreprocess = Module(new RobWbPreprocess(params, config))
  wbPreprocess.io.in       := io.writeback
  wbPreprocess.io.redirect := io.redirectIn
  val wb     = wbPreprocess.io.out
  val liveWb = Wire(chiselTypeOf(wb))
  for (port <- 0 until config.writebackPorts) {
    val ptr      = RobPtr.fromUInt(wb(port).bits.robIdx, config)
    val distance = (ptr.toUInt - commit.io.deqPtr.toUInt)(config.ptrWidth - 1, 0)
    val killed   = io.redirectIn.valid &&
      ptr.needFlush(RobPtr.fromUInt(io.redirectIn.bits.robIdx, config), io.redirectIn.bits.flushItself)
    liveWb(port)       := wb(port)
    liveWb(port).valid := wb(port).valid && distance < enqPtr.io.occupancy && !killed

  }

  io.snapshotCapture := 0.U.asTypeOf(io.snapshotCapture)
  for (lane <- 0 until config.renameWidth) {
    val req = io.enq.req(lane).bits
    enqPtr.io.enq(lane).valid := accepted(lane)
    enqPtr.io.enq(lane).bits  := pointers(lane)
    rab.io.enq(lane).valid    := accepted(lane)
    rab.io.enq(lane).bits     := req
    val candidate = exceptionGen.io.enq(lane)
    candidate                    := 0.U.asTypeOf(candidate)
    candidate.valid              := accepted(lane) && (req.hasException || req.replayInst || req.commitSelfFlush)
    candidate.bits.robIdx        := req.robIdx
    candidate.bits.robUopIdx     := req.robUopIdx
    candidate.bits.exceptionBits := req.exceptionBits
    candidate.bits.trapValue     := req.trapPayload
    val cause = ansercore.backend.exu.csr.ExceptionCause.code(req.exceptionBits)
    candidate.bits.tvalIsPcRelative := req.hasException && (cause === 0.U || cause === 1.U || cause === 12.U)
    candidate.bits.replayInst       := req.replayInst
    candidate.bits.flushPipe        := req.commitSelfFlush
    when(accepted(lane) && req.snapshotFirst) {
      io.snapshotCapture.valid       := true.B
      io.snapshotCapture.bits.slot   := req.snapshotSlot
      io.snapshotCapture.bits.robPtr := RobPtr.fromUInt(req.robIdx, config)
      io.snapshotCapture.bits.rabPtr := rab.io.enqPtr +
        PopCount((0 until lane).map(i => accepted(i) && io.enq.req(i).bits.needWriteRf))
    }
  }

  val walkPtrs = (0 until config.walkWidth).map(i => walkPtr + i.U)
  for ((bank, bankIndex) <- banks.zipWithIndex) {
    bank.io.head      := commit.io.deqPtr
    bank.io.occupancy := enqPtr.io.occupancy
    bank.io.readRowOH := commitBuffer.io.readRowOH
    bank.io.writeback := liveWb
    bank.io.redirect  := io.redirectIn
    for (row <- 0 until config.bankEntries) {
      bank.io.clear(row) := commit.io.retiredSlots(bankIndex) && commit.io.deqPtr.row === row.U
    }

    // Select the group before the shared admission grant. Only writeData.valid can modify the bank.
    val hits         = io.enq.req.zip(pointers).map { case (req, ptr) => req.valid && ptr.bank === bankIndex.U }
    val requests     = hits.zip(io.enq.req.map(_.bits))
    val first        = PriorityMux(requests)
    val last         = PriorityMux(requests.reverse)
    val previous     = bank.io.updateData
    val continuing   = previous.valid && previous.robIdx === first.robIdx
    val oldUops      = Mux(continuing, previous.enqueuedUops, 0.U)
    val acceptedUops = oldUops +& PopCount(hits)
    val destCount    = Mux(continuing, previous.realDestSize, 0.U) +&
      PopCount(requests.map { case (hit, req) => hit && req.needWriteRf })
    bank.io.writeAddr := RobPtr.fromUInt(first.robIdx, config).row
    bank.io.writeData.valid := io.enq.canAcceptForDispatch && VecInit(hits).asUInt.orR
    val entry = bank.io.writeData.bits
    entry.elements.foreach { case (name, data) =>
      data := Mux(continuing, previous.elements(name), 0.U.asTypeOf(data))
    }
    entry.valid := true.B
    entry.allocFlag     := Mux(continuing, previous.allocFlag, RobPtr.fromUInt(first.robIdx, config).flag)
    entry.lastIsRvc     := last.lastIsRvc
    entry.ftqPtr        := last.ftqPtr
    entry.ftqOffset     := last.lastOffset
    entry.commitType    := first.commitType
    entry.group         := Mux(continuing, previous.group, first.group)
    entry.enqueuedUops  := acceptedUops
    entry.pendingWB     := Mux(continuing, previous.pendingWB, first.group.numWB)
    entry.realDestSize  := destCount
    entry.needFlush     := (continuing && previous.needFlush) || requests
      .map { case (hit, req) =>
        hit && (req.hasException || req.replayInst || req.commitSelfFlush)
      }
      .reduce(_ || _)
    entry.fpWen         := (continuing && previous.fpWen) || requests.map { case (hit, req) => hit && req.fpWen }.reduce(_ || _)
    entry.flushPipe     := (continuing && previous.flushPipe) ||
      requests.map { case (hit, req) => hit && req.commitSelfFlush }.reduce(_ || _)
    entry.blockBackward := (continuing && previous.blockBackward) ||
      requests.map { case (hit, req) => hit && req.blockBackward }.reduce(_ || _)
    entry.isWfi         := first.isWfi
    when(bank.io.writeData.valid) {
      assert(
        first.group.numUops =/= 0.U && first.group.numUops <= params.uop.maxUopsPerEntry.U,
        "invalid ROB group size",
      )
      assert(first.group.numWB <= params.uop.maxWbPerEntry.U, "ROB completion capacity exceeded")
      assert(
        first.group.retireCount =/= 0.U && first.group.retireCount <= params.uop.maxArchInstrsPerEntry.U,
        "invalid ROB architecture count",
      )
      assert(acceptedUops <= first.group.numUops, "too many ROB group members")
      assert(destCount <= params.uop.maxArchDestsPerEntry.U, "ROB destination capacity exceeded")
      when(previous.valid) {
        assert(continuing, "ROB allocation overwrote a live entry with a different generation")
      }
      when(continuing) {
        assert(
          previous.allocFlag === RobPtr.fromUInt(first.robIdx, config).flag,
          "continued ROB group changed generation",
        )
        assert(previous.group.asUInt === first.group.asUInt, "continued ROB group description mismatch")
        assert(previous.ftqPtr === first.ftqPtr, "continued ROB group crossed FTQ entries")
        when(first.group.retireCount === 1.U) {
          assert(
            previous.ftqOffset === first.lastOffset && previous.lastIsRvc === first.lastIsRvc,
            "micro-operations changed architectural PC",
          )
        }
      }
      for (((hit, req), lane) <- requests.zipWithIndex) {
        when(hit) {
          assert(req.ftqPtr === first.ftqPtr, "ROB group crossed FTQ entries")
          when(first.group.retireCount === 1.U) {
            assert(
              req.lastOffset === first.lastOffset && req.lastIsRvc === first.lastIsRvc,
              "micro-operations changed architectural PC",
            )
          }
          assert(req.robIdx === first.robIdx, "different ROB entries collided in a bank")
          assert(req.group.asUInt === first.group.asUInt, "ROB group description mismatch")
          assert(req.robUopIdx === oldUops +& PopCount(hits.take(lane)), "non-contiguous ROB member admission")
        }
      }
    }
  }

  val currentLine = VecInit(banks.map(_.io.readData))
  val nextLine    = VecInit(banks.map(_.io.nextReadData))
  commitBuffer.io.current    := VecInit(banks.map(_.io.commitData))
  commitBuffer.io.next       := VecInit(banks.map(_.io.nextCommitData))
  commit.io.candidates       := commitBuffer.io.entries
  commit.io.lineTag          := commitBuffer.io.lineTag
  commit.io.lineValid        := commitBuffer.io.valid
  commit.io.consumed         := commitBuffer.io.consumed
  commit.io.blocked          := recovering || boundary.io.hasSavedBoundary || boundaryPcPending
  commit.io.nonSpecBusy      := io.nonSpecBusy
  commit.io.mmioBusy         := io.lsq.mmioBusy
  commit.io.interruptPending := io.csr.interrupt.valid
  commit.io.wfiEvent         := io.csr.wfiEvent
  commit.io.criticalError    := io.csr.criticalErrorState
  commit.io.oldestException  := exceptionGen.io.out
  // Walk may span two rows; reuse the same parallel reads without widening the retirement cache.
  val walkBanks   = VecInit((0 until config.bankCount).map(i => Mux(i.U < walkPtr.bank, nextLine(i), currentLine(i))))
  val walkEntries = VecInit(walkPtrs.map(ptr => walkBanks(ptr.bank)))
  val walkSizes   = VecInit(banks.zipWithIndex.map { case (bank, i) =>
    Mux(i.U < walkPtr.bank, bank.io.nextWalkDestSize, bank.io.walkDestSize)
  })
  val liveHead    = currentLine(commit.io.deqPtr.bank)
  io.pcQuery := commit.io.pcQuery
  val pcResponse = io.pcResponse.valid
  val resolvedPc = io.pcResponse.bits
  assert(pcResponse === RegNext(commit.io.pcQuery.valid, false.B), "retirement PC response must take exactly one cycle")
  boundaryPcPending := commit.io.boundary.valid
  val pendingContext = RegEnable(commit.io.boundary.bits, commit.io.boundary.valid)
  boundary.io.capture.valid                 := boundaryPcPending
  boundary.io.capture.bits.elements.foreach { case (name, data) =>
    pendingContext.elements.get(name).foreach(data := _)
  }
  boundary.io.capture.bits.pc               := resolvedPc
  boundary.io.capture.bits.fault            := pendingContext.fault || io.pcResponseFault.orR
  boundary.io.capture.bits.cause            := Mux(pendingContext.fault, pendingContext.cause, io.pcResponseFault)
  boundary.io.capture.bits.resumeSequential := io.pcResponseIsSequential
  boundary.io.capture.bits.trapValue        := Mux(
    !pendingContext.fault && io.pcResponseFault.orR,
    resolvedPc,
    Mux(pendingContext.tvalIsPcRelative, resolvedPc + pendingContext.trapValue, pendingContext.trapValue),
  )
  boundary.io.interrupt                     := io.csr.interrupt
  io.csr.trapRequest                        <> boundary.io.trapRequest
  boundary.io.trapResponse                  <> io.csr.trapResponse
  boundary.io.flushAccepted                 := io.flushAccepted
  io.preciseBoundaryPending                 := boundary.io.boundaryProtectionActive || commit.io.boundary.valid || boundaryPcPending || redirectBroadcastPending
  // The registered head already includes prior admissions. A contiguous group becomes
  // complete as soon as its last member is admitted, independently of the bank update mux.
  val cachedHead     = commitBuffer.io.entries(head.bank)
  val cachedLive     = commitBuffer.io.valid && cachedHead.valid && cachedHead.allocFlag === head.flag
  val headAdmissions = io.enq.req.map(r => r.valid && r.bits.robIdx === head.toUInt)
  val headCompleted  = io.enq.canAcceptForDispatch && VecInit(io.enq.req.zip(headAdmissions).map { case (r, hit) =>
    hit && r.bits.robUopIdx +& 1.U === r.bits.group.numUops
  }).asUInt.orR
  val headEnqEvent   = VecInit(exceptionGen.io.enq.map(r => r.valid && r.bits.robIdx === head.toUInt)).asUInt.orR
  val headReady      = (cachedLive && cachedHead.allEnqueued) || headCompleted
  val headBlocked    = (cachedLive && cachedHead.needFlush) || headEnqEvent || exceptionGen.io.headWbEvent
  val allowHead      = !recovering && !boundary.io.boundaryProtectionActive && !boundaryPcPending
  io.nonSpecHead.valid         := allowHead && headReady && (!headBlocked || exceptionGen.io.headFlushOnly)
  when(allowHead) {
    val bypassReady = liveHead.valid && liveHead.robIdx === head.toUInt && liveHead.allEnqueued
    assert(headReady === bypassReady, "head admission differs from live bank")
    when(bypassReady) {
      assert(headBlocked === liveHead.needFlush, "head exception differs from live bank")
    }
  }
  when(io.nonSpecHead.valid) {
    assert(!commit.io.boundary.bits.fault && !commit.io.boundary.bits.replay, "non-speculative issue crossed a fault")
  }
  io.nonSpecHead.bits          := commit.io.deqPtr.toUInt
  exceptionGen.io.redirect     := io.redirectIn
  for (i <- liveWb.indices) {
    exceptionGen.io.writeback(i).valid := liveWb(i).valid
    exceptionGen.io.writeback(i).bits.fromFull(liveWb(i).bits)
  }
  exceptionGen.io.retireBase   := commit.io.deqPtr.toUInt
  exceptionGen.io.retiredSlots := commit.io.retiredSlots

  io.commits        := commit.io.commits
  io.commits.isWalk := scanFire
  for (lane <- 0 until config.walkWidth) {
    io.commits.walkValid(lane)             := io.commits.isWalk && lane.U < walkRemaining
    io.commits.walkInfo(lane).realDestSize := walkSizes(walkPtrs(lane).bank)
    when(io.commits.walkValid(lane)) {
      assert(
        io.commits.walkInfo(lane).realDestSize === walkEntries(lane).realDestSize,
        "walk bypass changed destination count",
      )
      assert(
        walkEntries(lane).valid && walkEntries(lane).robIdx === walkPtrs(lane).toUInt,
        "Walk crossed a missing ROB entry",
      )
    }
  }
  rab.io.demand     := PopCount(io.enq.needAlloc)
  rab.io.commitSize := sumCounts(
    io.commits.info
      .zip(io.commits.commitValid)
      .map { case (info, valid) => Mux(valid, info.realDestSize, 0.U) }
  )
  rab.io.recovering := recovering
  rab.io.redirect   := io.redirectIn.valid
  rab.io.walkSize   := sumCounts(
    io.commits.walkInfo
      .zip(io.commits.walkValid)
      .map { case (info, valid) => Mux(valid, info.realDestSize, 0.U) }
  )

  io.rabCommits         := rab.io.rabCommits
  io.robDeqPtr          := commit.io.deqPtr
  io.flushOut           := boundary.io.flush
  io.lsq.lcommit        := PopCount(io.commits.info.zip(io.commits.commitValid).map { case (entry, valid) =>
    valid && (entry.commitType === CommitType.load.U || entry.commitType === CommitType.atomic.U)
  })
  io.lsq.scommit        := PopCount(io.commits.info.zip(io.commits.commitValid).map { case (entry, valid) =>
    valid && (entry.commitType === CommitType.store.U || entry.commitType === CommitType.atomic.U)
  })
  io.lsq.deqCount       := commit.io.deqCount
  io.lsq.pendingPtr     := commit.io.deqPtr
  io.csr.fflags.valid   := io.commits.info.zip(io.commits.commitValid).map { case (e, v) => v && e.wflags }.reduce(_ || _)
  io.csr.fflags.bits    := io.commits.info
    .zip(io.commits.commitValid)
    .map { case (e, v) => Mux(v && e.wflags, e.fflags, 0.U) }
    .reduce(_ | _)
  io.csr.dirtyFs        := io.commits.info.zip(io.commits.commitValid).map { case (e, v) => v && e.fpWen }.reduce(_ || _)
  io.csr.retiredInstr   := sumCounts(
    io.commits.info
      .zip(io.commits.commitValid)
      .map { case (e, v) => Mux(v, e.retireCount, 0.U) }
  )
  io.debug.occupancy    := enqPtr.io.occupancy
  io.debug.enqPtr       := enqPtr.io.enqPtr
  io.debug.head         := liveHead
  io.debug.rabOccupancy := rab.io.occupancy
  io.debug.rabPending   := rab.io.pending
  io.debug.recovering   := recovering || boundary.io.boundaryProtectionActive
}
