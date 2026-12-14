package ansercore.backend.rob

import chisel3._
import chisel3.util._
import ansercore.backend.Bundles._

/** ROB handshake fixture: positions are opaque keys into a synthetic PC map, not a frontend end-offset conversion. The
  * pcResponse input optionally supplies a non-sequential successor override at query capture. Real end-offset Packet
  * positions and the query/commit protocol are covered by InstPacketSpec and FrontendProtocolSpec.
  */
class RobTestHarness(val params: BundleParams = BundleParams(), writebackPorts: Int = 1) extends Module {
  val io  = IO(new RobIO(params, RobParams.from(params, writebackPorts)))
  val rob = Module(new Rob(params, writebackPorts))
  io <> rob.io
  val q    = rob.io.pcQuery
  val pc   = 0x1000.U + (q.bits.ftqOffset << 1)
  val next = Mux(io.pcResponse.valid, io.pcResponse.bits, pc + Mux(q.bits.isRvc, 2.U, 4.U))
  rob.io.pcResponse.valid       := RegNext(q.valid, false.B)
  rob.io.pcResponse.bits        := RegEnable(Mux(q.bits.successor, next, pc), q.valid)
  rob.io.pcResponseIsSequential := RegEnable(q.bits.successor && !io.pcResponse.valid, q.valid)
}
