// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

package ansercore.utils

import chisel3._
import chisel3.util._

/** Architectural addresses remain XLEN wide; this encoding is only for aligned PC storage. */
final case class AnsAddressParams(xlen: Int = 64, addressBits: Int = 48) {
  require(xlen == 64 && addressBits >= 39 && addressBits < xlen)
}

class AnsCompactPc(val config: AnsAddressParams = AnsAddressParams()) extends Bundle {
  val low          = UInt((config.addressBits - 1).W)
  val upperOnes    = Bool()
  def expand: UInt = Cat(Fill(config.xlen - config.addressBits, upperOnes), low, 0.U(1.W))
}

object AnsAddress {
  def canPack(pc: UInt, config: AnsAddressParams = AnsAddressParams()): Bool      = {
    val upper = pc(config.xlen - 1, config.addressBits)
    !pc(0) && (!upper.orR || upper.andR)
  }
  def pack(pc: UInt, config: AnsAddressParams = AnsAddressParams()): AnsCompactPc = {
    val result = Wire(new AnsCompactPc(config))
    result.low       := pc(config.addressBits - 1, 1)
    result.upperOnes := pc(config.xlen - 1)
    result
  }
  def bareFault(pc: UInt, config: AnsAddressParams = AnsAddressParams()): Bool    =
    pc(config.xlen - 1, config.addressBits).orR

  def pageFault(pc: UInt, virtualBits: Int): Bool = {
    require(virtualBits == 39 || virtualBits == 48)
    pc(63, virtualBits) =/= Fill(64 - virtualBits, pc(virtualBits - 1))
  }

  /** Fetch mode is zero for M-mode/Bare, eight for Sv39, or nine for Sv48. */
  def fetchFault(pc: UInt, mode: UInt): UInt = MuxLookup(mode, Mux(bareFault(pc), 1.U(6.W), 0.U(6.W)))(
    Seq(8.U -> Mux(pageFault(pc, 39), 12.U(6.W), 0.U(6.W)), 9.U -> Mux(pageFault(pc, 48), 12.U(6.W), 0.U(6.W)))
  )

  def frontendPc(halfword: UInt, mode: UInt): UInt = {
    require(halfword.getWidth == 47)
    Cat(Fill(16, mode =/= 0.U && halfword(46)), halfword, 0.U(1.W))
  }
}
