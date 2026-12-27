// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

package ansercore.backend

import chisel3._
import chisel3.simulator.EphemeralSimulator._
import ansercore.backend.Bundles.BundleParams
import ansercore.backend.datapath.{RFReadArbiter, ReadPortMember, ReadRetryPriority, RegFile, RegFileParams}
import ansercore.backend.dispatch.{BusyTable, DispatchParams, LsqEnqCtrl}
import ansercore.backend.issue.{Entries, IssueParams, IssueUtils, MultiWakeupQueue}
import ansercore.backend.rename.RenameRedirect
import ansercore.backend.rob.{RobBank, RobParams, RobRab}
import chisel3.simulator.scalatest.ChiselSim
import org.scalatest.flatspec.AnyFlatSpec
import scala.collection.mutable
import scala.util.Random

private class FlushOrderTable extends Module {
  val redirect  = IO(Input(chisel3.util.Valid(new RenameRedirect(BundleParams()))))
  val cancelled = IO(Output(UInt(256.W)))
  cancelled := VecInit((0 until 256).map(i => IssueUtils.flushByIndex(i.U(8.W), redirect))).asUInt
}

/** AnserCore cycle protocols. The reference queues and counters use plain Scala. */
class TimingV2Spec extends AnyFlatSpec with ChiselSim {
  override def buildDir: java.nio.file.Path =
    svsim.Workspace.getProjectRootOrCwd.resolve("out").resolve("chiselsim")

  private def zero(signal: Data): Unit = signal match {
    case x: Bool   => x.poke(false.B)
    case x: UInt   => x.poke(0.U)
    case x: Vec[_] => x.foreach(zero)
    case x: Record => x.elements.values.foreach(zero)
    case x         => fail(s"Unsupported input $x")
  }
  private val p                        = BundleParams()

  "Redirect order" should "flush exactly the younger half-ring excluding the opposite generation" in {
    simulate(new FlushOrderTable) { d =>
      zero(d.redirect)
      for {
        base  <- 0 until 256
        valid <- Seq(false, true)
        self  <- Seq(false, true)
      } {
        d.redirect.valid.poke(valid.B)
        d.redirect.bits.robIdx.poke(base.U)
        d.redirect.bits.flushItself.poke(self.B)
        val start    = if (self) 0 else 1
        val expected = (start until 128).foldLeft(BigInt(0))((bits, offset) => bits.setBit((base + offset) % 256))
        d.cancelled.expect((if (valid) expected else BigInt(0)).U)
      }
    }
  }

  "RAB" should "pack sparse requests, wrap from every bank and consume only previously granted credits" in {
    val c = RobParams.from(p).copy(rabSize = 32)
    simulate(new RobRab(p, c, earlyRequests = true)) { d =>
      val rng     = new Random(3012)
      val fifo    = mutable.Queue.empty[(Int, Int, Boolean, Boolean)]
      var credits = 0
      var head    = 0
      var tail    = 0
      var offsets = Set.empty[Int]
      zero(d.io.enq)
      zero(d.io.startWalk)
      d.io.redirect.poke(false.B)
      d.io.recovering.poke(false.B)
      d.io.walkSize.poke(0.U)
      d.io.walkLast.poke(false.B)
      d.io.replayPermit.poke(false.B)
      d.io.finish.poke(false.B)
      for (cycle <- 0 until 900) {
        val mask   = rng.nextInt(16)
        val demand = Integer.bitCount(mask)
        val allow  = demand + fifo.size <= 24
        val grant  = rng.nextInt(math.min(10, fifo.size - credits) + 1)
        val stop   = rng.nextInt(5)
        d.io.demand.poke(demand.U)
        d.io.occupancy.expect(fifo.size.U)
        d.io.enqPtr.value.expect((tail % 32).U)
        d.io.enqPtr.flag.expect(((tail & 32) != 0).B)
        d.io.deqPtr.value.expect((head % 32).U)
        d.io.deqPtr.flag.expect(((head & 32) != 0).B)
        d.io.pending.expect(credits.U)
        d.io.commitSize.poke(grant.U)
        d.io.hasPending.expect((credits != 0).B)
        d.io.rabCommits.isCommit.expect((credits != 0).B)
        d.io.commitEnd.expect((credits == 0 && grant == 0).B)
        val take   = math.min(4, credits)
        for (i <- 0 until 4) {
          d.io.rabCommits.commitValid(i).expect((i < take).B)
          if (i < take) {
            val (ld, pd, fp, move) = fifo.dequeue()
            val out                = d.io.rabCommits.info(i)
            out.ldest.expect(ld.U)
            out.pdest.expect(pd.U)
            out.rfWen.expect((!fp).B)
            out.fpWen.expect(fp.B)
            out.isMove.expect(move.B)
          }
          val present  = (mask & (1 << i)) != 0
          val accepted = allow && present && i < stop
          val ld       = 1 + rng.nextInt(31)
          val pd       = 1 + rng.nextInt(154)
          val writes   = rng.nextInt(4) != 0
          val fp       = rng.nextBoolean()
          val move     = !fp && rng.nextBoolean()
          d.io.needAlloc.get(i).poke(present.B)
          val e        = d.io.enq(i)
          e.valid.poke(accepted.B)
          e.bits.logicalDest.poke(ld.U)
          e.bits.pdest.poke(pd.U)
          e.bits.intWen.poke((writes && !fp).B)
          e.bits.fpWen.poke((writes && fp).B)
          e.bits.eliminatedMove.poke(move.B)
          if (accepted && writes) {
            fifo.enqueue((ld, pd, fp, move))
            tail += 1
          }
        }
        d.io.canAccept.expect(allow.B)
        if (take == 4) offsets += head % 4
        head += take
        credits += grant - take
        d.clock.step()
      }
      assert(head > 320 && offsets.size == 4)
    }
  }

  it should "replay an unaligned 256-entry ring across wrap and discard an interrupted scan" in {
    val config = RobParams.from(p)
    require(config.rabSize == 256)
    simulate(new RobRab(p, config, earlyRequests = true)) { d =>
      val io                                            = d.io
      zero(io.enq)
      zero(io.startWalk)
      io.redirect.poke(false.B)
      io.recovering.poke(false.B)
      io.walkSize.poke(0.U)
      io.walkLast.poke(false.B)
      io.replayPermit.poke(false.B)
      io.finish.poke(false.B)
      def enqueue(n: Int, base: Int, retire: Int): Unit = {
        io.demand.poke(n.U)
        io.commitSize.poke(retire.U)
        for (lane <- 0 until 4) {
          val r = io.enq(lane)
          io.needAlloc.get(lane).poke((lane < n).B)
          r.valid.poke((lane < n).B)
          r.bits.intWen.poke(true.B)
          r.bits.pdest.poke((base + lane).U)
        }
        d.clock.step()
      }
      for (i <- 0 until 63) enqueue(4, 8, if (i == 0) 0 else 4)
      enqueue(2, 8, 4)
      enqueue(0, 0, 2)
      enqueue(0, 0, 0)
      io.deqPtr.value.expect(254.U)
      for (i <- 0 until 4) enqueue(4, 32 + i * 4, 0)
      enqueue(3, 48, 0)
      enqueue(0, 0, 0)
      io.occupancy.expect(19.U)
      io.recovering.poke(true.B)
      def start(): Unit                                 = {
        io.startWalk.bits.value.poke(254.U)
        io.startWalk.valid.poke(true.B)
        d.clock.step()
        io.startWalk.valid.poke(false.B)
      }
      start()
      io.walkSize.poke(8.U)
      d.clock.step()
      io.walkSize.poke(0.U)
      io.redirect.poke(true.B)
      d.clock.step()
      io.redirect.poke(false.B)
      start()
      // Six, five and three new credits. The fourth beat is stalled.
      var sent                                          = 0
      val expected                                      = Seq(0, 4, 4, 0, 4, 2)
      for ((grant, cycle) <- Seq(6, 5, 3, 0, 0, 0).zipWithIndex) {
        io.walkSize.poke(grant.U)
        io.replayPermit.poke((cycle != 0 && cycle != 3).B)
        io.walkLast.poke((cycle == 2).B)
        io.walkWillEnd.expect((cycle == 5).B)
        for (lane <- 0 until 4) {
          io.rabCommits.walkValid(lane).expect((lane < expected(cycle)).B)
          if (lane < expected(cycle)) io.rabCommits.info(lane).pdest.expect((32 + sent + lane).U)
        }
        sent += expected(cycle)
        d.clock.step()
      }
      io.walkEnd.expect(true.B)
      io.replayPermit.poke(false.B)
      io.finish.poke(true.B)
      d.clock.step()
      io.finish.poke(false.B)
      io.recovering.poke(false.B)
      io.occupancy.expect(14.U)
      io.enqPtr.value.expect(12.U)
      io.enqPtr.flag.expect(true.B)
      enqueue(0, 0, 4)
      for (lane <- 0 until 4) {
        io.rabCommits.commitValid(lane).expect(true.B)
        io.rabCommits.info(lane).pdest.expect((32 + lane).U)
      }
    }
  }

  "ROB bank" should "track unfinished members across append, parallel completion, clear and generation changes" in {
    val cfg = RobParams.from(p, writebackPorts = 2)
    simulate(new RobBank(p, cfg)) { d =>
      val rng = new Random(7021)
      zero(d.io.redirect)
      zero(d.io.clear)
      zero(d.io.writeData)
      zero(d.io.writeback)
      d.io.occupancy.poke(1.U)
      for (group <- 0 until 128) {
        val row       = group % 16
        val ptr       = (group * 8) & 255
        d.io.head.flag.poke((ptr >= 128).B)
        d.io.head.value.poke((ptr & 127).U)
        d.io.readRowOH.poke((1 << row).U)
        d.io.writeAddr.poke(row.U)
        val in        = d.io.writeData
        in.bits.valid.poke(true.B)
        in.bits.allocFlag.poke((ptr >= 128).B)
        in.bits.group.numUops.poke(4.U)
        in.bits.group.numWB.poke(4.U)
        in.bits.group.retireCount.poke(1.U)
        var remaining = Set(0, 1, 2, 3)
        var admitted  = 0
        var flags     = 0
        var barrier   = false
        while (remaining.nonEmpty) {
          // Only admitted members can return. Sometimes two finish while a third joins.
          val eligible = rng.shuffle(remaining.toList.sorted.filter(_ < admitted))
          val done     = eligible.take(if (admitted == 4) 1 + rng.nextInt(2) else rng.nextInt(3))
          val append   = admitted < 4
          val block    = append && admitted == 1 && group % 2 == 0
          d.io.hasBlockBackward.expect(barrier.B)
          in.valid.poke(append.B)
          in.bits.pendingWB.poke((if (admitted == 0) 4 else 0).U)
          in.bits.realDestSize.poke(1.U)
          in.bits.blockBackward.poke(block.B)
          if (append) admitted += 1
          in.bits.enqueuedUops.poke(admitted.U)
          barrier ||= block
          zero(d.io.writeback)
          for ((member, port) <- done.zipWithIndex) {
            val wb = d.io.writeback(port)
            wb.valid.poke(true.B)
            wb.bits.robIdx.poke(ptr.U)
            wb.bits.robUopIdx.poke(member.U)
            wb.bits.completedCountField.get.poke(done.size.U)
            wb.bits.flagsField.get.valid.poke(true.B)
            wb.bits.flagsField.get.bits.poke((1 << member).U)
            remaining -= member
            flags |= 1 << member
          }
          if (done.size == 1 && !append) {
            // A completion for the other generation must not change the live row.
            val stale = d.io.writeback(1)
            stale.valid.poke(true.B)
            stale.bits.robIdx.poke((ptr ^ 128).U)
            stale.bits.completedCountField.get.poke(1.U)
            stale.bits.mmioField.get.poke(true.B)
          }
          d.io.readData.valid.expect(true.B)
          d.io.readData.pendingWB.expect(remaining.size.U)
          d.io.readData.realDestSize.expect(admitted.U)
          d.io.readData.fflags.expect(flags.U)
          d.io.readData.mmio.expect(false.B)
          d.io.commitData.normalReady.expect(remaining.isEmpty.B)
          d.clock.step()
        }
        in.valid.poke(false.B)
        zero(d.io.writeback)
        d.io.clear(row).poke(true.B)
        d.io.hasBlockBackward.expect(barrier.B)
        d.io.walkDestSize.expect(4.U)
        d.clock.step()
        d.io.clear(row).poke(false.B)
        d.io.hasBlockBackward.expect(false.B)
        d.io.readData.valid.expect(false.B)
      }
    }
  }

  "BusyTable" should "resolve overlapping destinations without mixing producer dependencies" in {
    simulate(new BusyTable(p.copy(physicalRegWidth = 6), 1, 40, 1, 2, 1, 1, isInt = true)) { d =>
      val port          = d.io.read.head
      port.req.poke(37.U)
      def clear(): Unit =
        Seq(d.io.allocPregs, d.io.wbPregs, d.io.wakeUp, d.io.cancel, d.io.ldCancel).foreach(zero)
      clear()
      d.reset.poke(true.B)
      d.clock.step()
      d.reset.poke(false.B)
      for (mask <- 0 until 64) {
        def set(bit: Int) = (mask & (1 << bit)) != 0
        clear()
        // Start each experiment with a pending writer to p37.
        d.io.allocPregs.head.valid.poke(true.B)
        d.io.allocPregs.head.bits.poke(37.U)
        d.clock.step()
        d.io.allocPregs.head.valid.poke(set(0).B)
        d.io.wbPregs.head.valid.poke(set(1).B)
        d.io.wbPregs.head.bits.poke(37.U)
        for ((w, i) <- d.io.wakeUp.zipWithIndex) {
          w.valid.poke(set(2 + i).B)
          w.bits.rfWen.poke(true.B)
          w.bits.pdest.poke(37.U)
          w.bits.is0Lat.poke((i == 0).B)
          w.bits.loadDependency(i).poke(1.U)
        }
        d.io.cancel.head.intWen.poke(set(4).B)
        d.io.cancel.head.pdest.poke(37.U)
        d.io.ldCancel(1).first.poke(set(5).B)
        d.clock.step()
        clear()
        val first         = set(2) && !set(4)
        val second        = set(3) && !set(5)
        val wake          = !set(0) && !set(1)
        port.busy.expect((set(0) || (!set(1) && !first && !second)).B)
        port.loadDependency(0).expect((if (wake && first) 2 else 0).U)
        port.loadDependency(1).expect((if (wake && !first && second) 2 else 0).U)
      }
    }
  }

  "Read denial" should "agree with a serial port scan including same-owner conflicts and boosts" in {
    // Number sources by 2 * EXU + operand. EXU 1 competes with itself on port 0.
    val order = Seq(Seq(3, 0, 2, 5), Seq(4, 1))
    val ports = order.zipWithIndex.map { case (members, port) =>
      port -> members.zipWithIndex.map { case (id, rank) => ReadPortMember(id / 2, id % 2, port, rank) }
    }.toMap
    simulate(new RFReadArbiter(ports, nPorts = 2, nExu = 3, numSrc = 2, addrWidth = 8)) { d =>
      for {
        mask  <- 0 until 64
        boost <- -1 until 3
      } {
        val active = (0 until 6).filter(id => (mask & (1 << id)) != 0).toSet
        d.io.boostExuOH.poke((if (boost < 0) 0 else 1 << boost).U)
        for (id <- 0 until 6) {
          d.io.reqValid(id / 2)(id % 2).poke(active(id).B)
          d.io.reqAddr(id / 2)(id % 2).poke((id + 1).U)
        }
        val lost   = order.zipWithIndex.flatMap { case (ids, port) =>
          val pending = ids.filter(active)
          val winner  = pending.find(_ / 2 == boost).orElse(pending.headOption)
          d.io.portAddr(port).expect(winner.fold(0)(_ + 1).U)
          pending.filterNot(winner.contains)
        }
        for (e <- 0 until 3) {
          d.io.denied(e).expect(lost.exists(_ / 2 == e).B)
          for (i <- 0 until 2) d.io.grant(e)(i).expect((!lost.contains(2 * e + i)).B)
        }
        d.clock.step()
      }
    }
  }

  "LSQ" should "assign each accepted memory operation its program-order indices through every four-lane stop" in {
    simulate(new LsqEnqCtrl(p)) { d =>
      zero(d.io.redirect)
      zero(d.io.fromMem)
      zero(d.io.enq.req)
      zero(d.io.enq.iqAccept)
      d.clock.step()
      val mask                                 = (1 << p.queueIndexWidth) - 1
      var loads, stores, lastLoads, lastStores = 0
      // Empty, LQ, SQ, both. Return each batch of credits on the next cycle.
      for {
        pattern <- 0 until 256
        stop    <- 0 to 4
      } {
        d.io.enq.canAccept.expect(true.B)
        d.io.lqFreeCount.expect((DispatchParams.lqEntries - lastLoads).U)
        d.io.sqFreeCount.expect((DispatchParams.sqEntries - lastStores).U)
        d.io.fromMem.lcommit.poke(lastLoads.U)
        d.io.fromMem.scommit.poke(lastStores.U)
        val beforeLoads  = loads
        val beforeStores = stores
        val expected     = (0 until 4).map { lane =>
          val op       = (pattern >> (2 * lane)) & 3
          val req      = d.io.enq.req(lane)
          req.valid.poke((op != 0).B)
          req.bits.allocate.poke(op.U)
          d.io.enq.iqAccept(lane).poke((lane < stop || op == 0 && lane > stop).B)
          val accepted = op != 0 && lane < stop
          val result   = (accepted, loads & mask, stores & mask)
          if (accepted && (op & 1) != 0) loads += 1
          if (accepted && (op & 2) != 0) stores += 1
          result
        }
        lastLoads = loads - beforeLoads
        lastStores = stores - beforeStores
        d.clock.step()
        for ((out, (valid, lq, sq)) <- d.io.toLsq.req.zip(expected)) {
          out.valid.expect(valid.B)
          if (valid) {
            out.bits.lqIdx.expect(lq.U)
            out.bits.sqIdx.expect(sq.U)
          }
        }
      }
      assert(loads > mask && stores > mask)
    }
  }

  "Read retry" should "rotate fairly across holes, kills and changes of dynamic owner" in {
    val ports = 13
    simulate(new ReadRetryPriority(p, ports)) { d =>
      val rng      = new Random(735)
      val owner    = Array.fill(ports)(-1)
      val failures = Array.fill(ports)(0)
      var start    = 0
      var boosted  = Set.empty[Int]
      for (cycle <- 0 until 1000) {
        val flush                    = cycle > 30 && rng.nextInt(13) == 0
        val target                   = rng.nextInt(256)
        val self                     = rng.nextBoolean()
        def killed(id: Int): Boolean = {
          val diff = ((id >> 2) - target) & 255
          id >= 0 && flush && ((self && diff == 0) || (diff > 0 && diff < 128))
        }
        d.io.flush.valid.poke(flush.B)
        d.io.flush.bits.robIdx.poke(target.U)
        d.io.flush.bits.flushItself.poke(self.B)
        val candidates               = (0 until ports).map { i =>
          val valid    = cycle < 30 || rng.nextInt(5) != 0
          val id       = if (owner(i) < 0 || (cycle > 30 && rng.nextInt(20) == 0)) rng.nextInt(1024) else owner(i)
          val accepted = valid && cycle > 30 && rng.nextInt(11) == 0
          val failed   = valid && !accepted && (cycle < 30 || rng.nextBoolean())
          val req      = d.io.request(i)
          req.valid.poke(valid.B)
          req.bits.robIdx.poke((id >> 2).U)
          req.bits.robUopIdx.poke((id & 3).U)
          d.io.readFailed(i).poke(failed.B)
          d.io.accepted(i).poke(accepted.B)
          val boost    = valid && owner(i) == id && failures(i) >= 7 && !killed(id)
          if (accepted || killed(owner(i)) || (valid && killed(id))) {
            owner(i)    = -1
            failures(i) = 0
          } else if (valid) {
            if (owner(i) != id) failures(i) = 0
            if (failed) failures(i) += 1
            owner(i)                        = id
          }
          boost
        }
        val chosen                   = (0 until ports).map(off => (start + off) % ports).find(candidates)
        d.io.boostExuOH.expect(chosen.map(i => 1 << i).getOrElse(0).U)
        chosen.foreach { i =>
          start = (i + 1) % ports
          boosted += i
        }
        d.clock.step()
      }
      assert(boosted.size == ports)
    }
  }

  "PRF" should "capture the pre-write row and its own bank select, including x0 and unused addresses" in {
    val config =
      RegFileParams(180, 64, 8, 2, 2, hasZero = true, captureBanks = true, predecodeRead = true, predecodeWrite = true)
    simulate(new RegFile(config)) { d =>
      val model                                                   = Array.fill(180)(BigInt(0))
      val rng                                                     = new Random(461)
      def select(sel: datapath.RegFileSelection, addr: Int): Unit = {
        sel.bank.poke((1 << (addr % 4)).U)
        sel.row.poke((if (addr < 180) BigInt(1) << (addr / 4) else BigInt(0)).U)
      }
      for (cycle <- 0 until 550) {
        val w0     = if (cycle < 90) cycle * 2 else rng.nextInt(180)
        val writes = Seq(w0, (w0 + 1) % 180)
        val reads  = Seq(w0, if (cycle % 7 == 0) 0 else rng.nextInt(256))
        val data   = Seq.fill(2)(BigInt(64, rng))
        for (i <- 0 until 2) {
          val w = d.io.write(i)
          w.wen.poke(true.B)
          w.addr.poke(writes(i).U)
          select(w.selection.get, writes(i))
          w.data.poke(data(i).U)
          val r = d.io.read(i)
          r.addr.poke(reads(i).U)
          select(r.selection.get, reads(i))
        }
        d.clock.step()
        if (cycle >= 90) {
          for (i <- 0 until 2) d.io.read(i).data.expect(model.lift(reads(i)).getOrElse(BigInt(0)).U)
        }
        for (i <- 0 until 2 if writes(i) != 0) model(writes(i)) = data(i)
      }
    }
  }

  "IQ transfer" should "preserve the physical port rank even with only slot one occupied" in {
    val iq = IssueParams.allIQs.head
    simulate(new Entries(p, iq)) { d =>
      val in = d.io
      Seq(
        in.flush,
        in.enq,
        in.wakeUpFromWB,
        in.wakeUpFromIQ,
        in.data0Cancel,
        in.ldCancel,
        in.history,
        in.data0Resp,
        in.data1Resp,
        in.deqSelOH,
      ).foreach(zero)
      for {
        free <- 0 to iq.numOthers
        mask <- 0 until 4
      } {
        d.reset.poke(true.B)
        zero(in.enq)
        d.clock.step()
        d.reset.poke(false.B)
        val used      = iq.numOthers - free
        // Fill lower slots in order. Nothing can issue in this test.
        for (i <- 0 until used) {
          in.enq(0).valid.poke(true.B)
          in.enq(0).bits.status.robIdx.poke(i.U)
          in.enqEntryEnqReady(0).expect(true.B)
          d.clock.step()
        }
        for (port <- 0 until 2) {
          in.enq(port).valid.poke(((mask & (1 << port)) != 0).B)
          in.enq(port).bits.status.robIdx.poke((32 + port).U)
        }
        d.clock.step()
        zero(in.enq)
        val moveGroup = Integer.bitCount(mask) <= free
        for (port <- 0 until 2) {
          val occupied = (mask & (1 << port)) != 0
          val moves    = occupied && moveGroup && port < free
          in.enqEntryEnqReady(port).expect((!occupied || moves).B)
          in.othersEntryEnqSelVec(port).expect((if (moves) BigInt(1) << (used + port) else BigInt(0)).U)
        }
        d.clock.step()
        assert(in.valid.peek().litValue.bitCount == used + Integer.bitCount(mask))
      }
    }
  }

  "Positive latency wakeups" should "count Data0 once and suppress failed or redirected producers" in {
    simulate(new MultiWakeupQueue(Set(1, 2, 3), p, fromData0 = true, earlyFlush = true)) { d =>
      for {
        latency <- 1 to 3
        mode    <- Seq("send", "data0", "data1", "redirect")
      } {
        val next = d.nextFlush.get
        zero(d.io.flush)
        zero(next)
        zero(d.io.enq)
        d.io.enq.bits.uop.robIdx.poke(23.U)
        d.io.enq.bits.uop.pdest.poke(51.U)
        d.io.enq.bits.uop.loadDependency(0).poke(1.U)
        d.io.enq.bits.lat.poke(latency.U)
        for (cycle <- 0 to latency + 1) {
          val kill = mode == "redirect"
          d.io.enq.valid.poke((cycle == 0).B)
          d.io.enq.bits.latencyOH.get.poke((if (cycle == 0) 1 << (latency - 1) else 0).U)
          d.io.flush.data0Fail.poke((mode == "data0" && cycle == 0).B)
          d.io.flush.data1Fail.poke((mode == "data1" && cycle == 1).B)
          next.valid.poke((kill && cycle == latency - 1).B)
          next.bits.robIdx.poke(22.U)
          d.io.flush.redirect.valid.poke((kill && cycle == latency).B)
          d.io.flush.redirect.bits.robIdx.poke(22.U)
          // A Data1 failure cannot retract a latency-one broadcast.
          val send = cycle == latency && (mode == "send" || (mode == "data1" && latency == 1))
          d.io.deq.valid.expect(send.B)
          if (send) {
            d.io.deq.bits.pdest.expect(51.U)
            d.io.deq.bits.loadDependency(0).expect((if (latency == 1) 2 else 0).U)
          }
          d.clock.step()
        }
      }
    }
  }
}
