package ansercore.frontend

/** Shared wire dimensions, matching frontend-refactor 2b67b51 with five query ports. This project provides interface
  * definitions only; it does not build the reference frontend.
  */
object FrontendParameters {
  val decodeWidth           = 4
  val ftqEntries            = 32
  val fetchBlockNumSlots    = 12
  val fetchBlockOffsetWidth = chisel3.util.log2Ceil(fetchBlockNumSlots)
  val pcWidth               = 47
  val numPredQueryPorts     = 5
}
