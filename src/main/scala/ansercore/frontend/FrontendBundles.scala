package ansercore.frontend

import chisel3._
import ansercore.frontend.ftq.FTQPosition

object FrontendExcept extends ChiselEnum {
  val none, pageFault, accessFault = Value
}

/** Addresses use halfword units. cfiPC is the instruction start, not its end. */
class FTQPredQueryResp extends Bundle {
  val cfiPC  = UInt(FrontendParameters.pcWidth.W)
  val taken  = Bool()
  val target = UInt(FrontendParameters.pcWidth.W)
}

/** Requester view; each response is combinational in the request cycle. */
class FTQPredQueryIO extends Bundle {
  val req  = Output(new FTQPosition)
  val resp = Input(new FTQPredQueryResp)
}
