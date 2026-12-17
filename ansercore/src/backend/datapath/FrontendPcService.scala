// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

package ansercore.backend.datapath

import ansercore.backend.BackendParameters

import ansercore.frontend.ftq.FTQPtr

import chisel3._
import chisel3.util._
import ansercore.backend.Bundles._
import ansercore.frontend._
import ansercore.frontend.ftq.FTQPosition

/** Registers direct FTQ responses; no FTQ contents or allocation state are stored here. */
class FrontendPcService(val params: BundleParams = BundleParams()) extends Module {
  require(params.pcWidth == 64 && params.xlen == 64)
  val io = IO(new Bundle {
    val predQuery            = Vec(BackendParameters.numPredQueryPorts, new FTQPredQueryIO)
    val read                 = Vec(3, new PcTargetReadPort(params))
    val bju                  = new BjuPcReadPort(params)
    val retire               = Input(Valid(new RetirePcQuery(params)))
    val response             = Output(Valid(UInt(params.pcWidth.W)))
    val responseIsSequential = Output(Bool())
    val xretTarget           = Input(Valid(new XretTarget(params)))
    val xretTargetConsumed   = Output(Valid(UInt(params.robIndexWidth.W)))
  })

  def bytePc(half: UInt): UInt                                                     = Cat(0.U((64 - BackendParameters.pcWidth - 1).W), half, 0.U(1.W))
  def request(port: Int, ptr: FTQPtr, offset: UInt, valid: Bool): FTQPredQueryResp = {
    val held     = RegInit(0.U.asTypeOf(new FTQPosition))
    val position = Wire(new FTQPosition)
    position.ptr           := ptr
    position.offset        := offset
    when(valid) {
      held := position
      assert(offset < params.predictWidth.U, "FTQ query offset is outside the fetch block")
    }
    io.predQuery(port).req := Mux(valid, position, held)
    io.predQuery(port).resp
  }

  io.read.zipWithIndex.foreach { case (r, port) =>
    val prediction = request(port, r.ftqPtr, r.ftqOffset, r.valid)
    r.pc := RegEnable(bytePc(prediction.cfiPC), r.valid)
  }
  val b   = io.bju
  val bp  = request(3, b.ftqPtr, b.ftqOffset, b.valid)
  val bpc = bytePc(bp.cfiPC)
  b.pc             := RegEnable(bpc, b.valid)
  b.predictedTaken := RegEnable(bp.taken, b.valid)
  b.predictedNext  := RegEnable(Mux(bp.taken, bytePc(bp.target), bpc + Mux(b.isRvc, 2.U, 4.U)), b.valid)

  val q       = io.retire.bits
  val rp      = request(4, q.ftqPtr, q.ftqOffset, io.retire.valid)
  val pc      = bytePc(rp.cfiPC)
  val next    = Mux(rp.taken, bytePc(rp.target), pc + Mux(q.isRvc, 2.U, 4.U))
  val xretHit = io.xretTarget.valid && io.xretTarget.bits.robIdx === q.robIdx && q.successor
  val answer  = Mux(q.successor, Mux(xretHit, io.xretTarget.bits.target, next), pc)
  io.response.valid           := RegNext(io.retire.valid, false.B)
  io.response.bits            := RegEnable(answer, io.retire.valid)
  io.responseIsSequential     := RegEnable(q.successor && !xretHit && !rp.taken, io.retire.valid)
  io.xretTargetConsumed.valid := io.retire.valid && xretHit
  io.xretTargetConsumed.bits  := q.robIdx
}
