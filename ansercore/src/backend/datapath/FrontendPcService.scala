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
import ansercore.backend.rename.RenameRedirect
import ansercore.backend.issue.IssueUtils
import ansercore.backend.rob.{RobParams, RobPtr}
import ansercore.utils.AnsAddress

/** Registers direct FTQ responses; no FTQ contents or allocation state are stored here. */
class FrontendPcService(val params: BundleParams = BundleParams()) extends Module {
  require(params.pcWidth == 64 && params.xlen == 64)
  val io = IO(new Bundle {
    val fetchMode            = Input(UInt(4.W))
    val flush                = Input(Valid(new RenameRedirect(params)))
    val fetchFault           = Input(Valid(new FetchFaultTarget(params)))
    val predQuery            = Vec(BackendParameters.numPredQueryPorts, new FTQPredQueryIO)
    val read                 = Vec(3, new PcTargetReadPort(params))
    val bju                  = new BjuPcReadPort(params)
    val retire               = Input(Valid(new RetirePcQuery(params)))
    val debugRead            = Input(Valid(new FTQPosition))
    val debugPc              = Output(UInt(params.pcWidth.W))
    val response             = Output(Valid(UInt(params.pcWidth.W)))
    val responseFault        = Output(UInt(6.W))
    val responseIsSequential = Output(Bool())
    val xretTarget           = Input(Valid(new XretTarget(params)))
    val xretTargetConsumed   = Output(Valid(UInt(params.robIndexWidth.W)))
  })

  def bytePc(half: UInt): UInt                                                     = AnsAddress.frontendPc(half, io.fetchMode)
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

  val q             = io.retire.bits
  val debug         = io.debugRead.bits
  val queryPtr      = Mux(io.retire.valid, q.ftqPtr, debug.ptr)
  val queryOffset   = Mux(io.retire.valid, q.ftqOffset, debug.offset)
  val rp            = request(4, queryPtr, queryOffset, io.retire.valid || io.debugRead.valid)
  val pc            = bytePc(rp.cfiPC)
  val next          = Mux(rp.taken, bytePc(rp.target), pc + Mux(q.isRvc, 2.U, 4.U))
  val xretHit       = io.xretTarget.valid && io.xretTarget.bits.robIdx === q.robIdx && q.successor
  val faultValid    = RegInit(false.B)
  val faultTarget   = Reg(new FetchFaultTarget(params))
  val faultKilled   = faultValid && IssueUtils.needFlush(faultTarget.robIdx, io.flush)
  val faultHit      = faultValid && !faultKilled && q.successor && faultTarget.robIdx === q.robIdx
  val faultConsumed = io.retire.valid && faultHit
  when(faultKilled || faultConsumed)(faultValid := false.B)
  val faultArrives  = io.fetchFault.valid && !IssueUtils.needFlush(io.fetchFault.bits.robIdx, io.flush)
  val robParams     = RobParams.from(params)
  val incomingOlder = RobPtr
    .fromUInt(io.fetchFault.bits.robIdx, robParams)
    .isBefore(RobPtr.fromUInt(faultTarget.robIdx, robParams))
  when(faultArrives && (!faultValid || faultKilled || faultConsumed || incomingOlder)) {
    faultValid  := true.B
    faultTarget := io.fetchFault.bits
  }
  // Only the oldest target fault can reach retirement; its trap flushes all younger targets.
  val answer        = Mux(q.successor, Mux(faultHit, faultTarget.target, Mux(xretHit, io.xretTarget.bits.target, next)), pc)
  val answerFault   = Mux(faultHit, faultTarget.cause, Mux(q.successor, AnsAddress.fetchFault(answer, io.fetchMode), 0.U))
  io.response.valid           := RegNext(io.retire.valid, false.B)
  io.response.bits            := RegEnable(answer, io.retire.valid)
  io.responseFault            := RegEnable(answerFault, 0.U, io.retire.valid)
  io.responseIsSequential     := RegEnable(q.successor && !faultHit && !xretHit && !rp.taken, io.retire.valid)
  io.debugPc                  := pc
  io.xretTargetConsumed.valid := io.retire.valid && xretHit
  io.xretTargetConsumed.bits  := q.robIdx
}
