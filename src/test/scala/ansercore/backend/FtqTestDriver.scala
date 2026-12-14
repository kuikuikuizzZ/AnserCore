package ansercore.backend

import ansercore.frontend.ifu.ibuffer.InstPacket

import ansercore.frontend.ftq.FTQPtr

import chisel3._
import chisel3.util._
import chiseltest._
import ansercore.backend.Bundles._
import ansercore.frontend.FTQPredQueryIO
import ansercore.{BackendFetchAction, BackendRedirect}

/** Independent software FTQ responder. This model checks the local interface contract, not frontend RTL. */
class FtqTestDriver(
  queries:  Vec[FTQPredQueryIO],
  redirect: Valid[BackendRedirect],
  clock:    Clock,
  advance:  Option[() => Unit] = None,
) {
  private case class Block(ptr: Int, base: BigInt, end: Int, target: BigInt, taken: Boolean)
  private val entries   = queries.head.req.ptr.entries
  private var blocks    = Vector.empty[Block]
  private var memory    = Map.empty[Int, Block]
  private var positions = Map.empty[(Int, Int), BigInt]
  private var next      = 0
  private var expected  = Option.empty[BigInt]

  private def index(ptr: FTQPtr): Int =
    ptr.value.peek().litValue.toInt + (if (ptr.flag.peek().litToBoolean) entries else 0)

  def respond(): Unit = queries.foreach { q =>
    val id     = index(q.req.ptr)
    val offset = q.req.offset.peek().litValue.toInt
    memory.get(id).foreach { b =>
      val pc = positions.getOrElse((id, offset), b.base + 2 * (offset - 1))
      q.resp.cfiPC.poke(((pc.max(0) >> 1) & ((BigInt(1) << 47) - 1)).U)
      q.resp.taken.poke((b.taken && offset == b.end).B)
      q.resp.target.poke((b.target >> 1).U)
    }
  }

  def observe(): Unit = {
    val active = redirect.valid.peek().litToBoolean
    if (active) {
      val id      = index(redirect.bits.redirectPosition.ptr)
      val offset  = redirect.bits.redirectPosition.offset.peek().litValue.toInt
      val target  = redirect.bits.target.peek().litValue << 1
      val taken   = redirect.bits.mispredict.peek().litToBoolean && redirect.bits.fetchAction.peek().litValue == 2
      val replay  = redirect.bits.fetchAction.peek().litValue == 0
      val old     = memory(id)
      val isRvc   = positions.get((id, offset)).exists(_ == old.base + 2 * offset)
      val discard = replay && (offset == 0 || (offset == 1 && !isRvc))
      next = (id + (if (discard) 0 else 1)) % (2 * entries)
      memory += id -> old.copy(
        end    = if (replay && !discard) offset - (if (isRvc) 1 else 2) else offset,
        target = target,
        taken  = taken,
      )
      expected = Some(target)
      blocks = Vector.empty
    }
  }

  def step(n: Int = 1): Unit = for (_ <- 0 until n) {
    respond()
    observe()
    advance.fold(clock.step())(_())
    respond()
  }

  def pcFor(ptr: FTQPtr, offset: UInt): BigInt                                                             = {
    val id  = index(ptr)
    val off = offset.peek().litValue.toInt
    positions.getOrElse((id, off), memory(id).base + 2 * (off - 1))
  }
  def offset(pc: BigInt): Int                                                                              = {
    val b = blocks.find(b => pc >= b.base && pc <= b.base + 2 * b.end).get
    positions
      .collectFirst { case ((id, off), address) if id == b.ptr && address == pc => off }
      .getOrElse(((pc - b.base) / 2).toInt + 1)
  }
  def publish(base: BigInt, end: Int, nextPc: BigInt, taken: Boolean = false, fault: Boolean = false): Int = {
    require(base >= 0 && base < (BigInt(1) << 48), "frontend cannot represent this complete Bare fetch address")
    require(nextPc >= 0 && nextPc < (BigInt(1) << 48), "frontend cannot represent this complete Bare prediction")
    expected.foreach(e => require(base == e, s"frontend expected $e, got $base"))
    val id = next
    memory += id -> Block(id, base, end, nextPc, taken)
    positions = positions.filterNot(_._1._1 == id)
    blocks :+= Block(id, base, end, nextPc, taken)
    next      = (next + 1) % (2 * entries)
    expected  = Some(nextPc)
    id
  }
  def predictTaken(pc: BigInt, target: BigInt): Unit                                                       = {
    blocks.find(b => pc >= b.base && pc <= b.base + 2 * b.end) match {
      case Some(block) =>
        require(block == blocks.last, "prediction must describe the latest fetched block")
        val updated = block.copy(end = ((pc - block.base) / 2).toInt + 1, target = target, taken = true)
        memory += block.ptr -> updated
        blocks   = blocks.dropRight(1) :+ updated
        expected = Some(target)
      case None        => publish(pc, 1, target, taken = true)
    }
  }
  def anchor(inst: InstPacket, pc: BigInt): Unit                                                           = {
    if (!blocks.exists(b => pc >= b.base && pc <= b.base + 2 * b.end)) publish(pc, 11, pc + 24)
    val b           = blocks.find(b => pc >= b.base && pc <= b.base + 2 * b.end).get
    val instruction = inst.inst.peek().litValue
    val compressed  = (instruction & 3) != 3
    val end         = ((pc - b.base) / 2).toInt + (if (compressed) 0 else 1)
    inst.ftqPtr.value.poke((b.ptr % entries).U)
    inst.ftqPtr.flag.poke((b.ptr >= entries).B)
    inst.endOffset.poke(end.U)
    inst.isLastInFetchBlock.poke((end == b.end).B)
    positions += (b.ptr, end) -> pc
    respond()
  }
}
