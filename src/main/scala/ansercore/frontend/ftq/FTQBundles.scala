package ansercore.frontend.ftq

import chisel3._
import ansercore.frontend.FrontendParameters

/** Full FTQ identity: a wrap generation and an entry index. */
class FTQPtr extends ansercore.utils.CircularQueuePtr[FTQPtr](FrontendParameters.ftqEntries) {
  override protected def newPtr: FTQPtr = new FTQPtr
}

class FTQPosition extends Bundle {
  val ptr    = new FTQPtr
  val offset = UInt(FrontendParameters.fetchBlockOffsetWidth.W)
}
