package ansercore

import chisel3._
import chisel3.util._
import ansercore.frontend.{FTQPredQueryIO, FrontendParameters}
import ansercore.frontend.ftq.FTQPosition
import ansercore.frontend.ifu.ibuffer.InstPacket

/** Backend view of the shared frontend interface. */
class BackendFrontendIO extends Bundle {
  val fencei    = Output(Bool())
  val commit    = Valid(new FTQPosition)
  val redirect  = Valid(new BackendRedirect)
  val predQuery = Vec(FrontendParameters.numPredQueryPorts, new FTQPredQueryIO)
  val fromIFU   = Flipped(Vec(FrontendParameters.decodeWidth, Decoupled(new InstPacket)))
}

class BackendRedirect extends Bundle {
  val redirectPosition = new FTQPosition
  val target           = UInt(FrontendParameters.pcWidth.W)
  val fetchAction      = BackendFetchAction()
  val mispredict       = Bool()

  def actualTaken: Bool = mispredict && fetchAction === BackendFetchAction.useTarget
}

object BackendFetchAction extends ChiselEnum {
  val replayInst, nextInst, useTarget, waitForResume = Value
}
