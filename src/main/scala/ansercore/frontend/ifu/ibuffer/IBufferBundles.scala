package ansercore.frontend.ifu.ibuffer

import chisel3._
import ansercore.frontend.{FrontendExcept, FrontendParameters}
import ansercore.frontend.ftq.FTQPtr

/** Instruction packet from the frontend. endOffset identifies the last halfword. */
class InstPacket extends Bundle {
  // For a 16-bit instruction, only inst(15, 0) is meaningful.
  val inst               = UInt(32.W)
  val isLastInFetchBlock = Bool()
  val ftqPtr             = new FTQPtr
  val endOffset          = UInt(FrontendParameters.fetchBlockOffsetWidth.W)
  val except             = FrontendExcept()
}
