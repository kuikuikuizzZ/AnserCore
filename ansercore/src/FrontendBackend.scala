// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

package ansercore

import chisel3._
import ansercore.backend.{Backend, BackendDebugIO, BackendMemIO, BackendParameters, BackendRecoveryProbe}
import ansercore.backend.Bundles.BundleParams
import ansercore.backend.exu.ExuModel
import ansercore.backend.exu.csr.{CsrMmuContext, CsrPlatformIO}
import ansercore.frontend.Frontend
import ansercore.frontend.ifu.icache.ICacheL2IO
import ansercore.mem.MemModel
import circt.stage.ChiselStage

/** Core composition. Backend and the selected memory block are siblings; the system supplies instruction services. */
class FrontendBackend(
  val params:         BundleParams = BundleParams(),
  val exuModel:       ExuModel     = ExuModel.Stub,
  val memModel:       MemModel     = MemModel.SoftMemDpi(),
  val enableSimProbe: Boolean      = false,
  val enableSoftMmu:  Boolean      = false,
  val enableMonitor:  Boolean      = false,
) extends Module {
  val io       = IO(new Bundle {
    val resetVector = Input(UInt(BackendParameters.pcWidth.W))
    val mmu         = new FrontendMMUIO
    val l2          = new ICacheL2IO
    val platform    = Input(new CsrPlatformIO)
    val mem         = Option.when(memModel.external)(new BackendMemIO(params))
    val debug       = Output(new BackendDebugIO(params))
    val simProbe    = Option.when(enableSimProbe)(Output(new BackendRecoveryProbe(params)))
    val mmuContext  = Option.when(enableSoftMmu)(Output(new CsrMmuContext))
  })
  val frontend = Module(new Frontend)
  val backend  = Module(
    new Backend(
      params,
      exuModel       = exuModel,
      enableSimProbe = enableSimProbe,
      enableSoftMmu  = enableSoftMmu,
      enableMonitor  = enableMonitor,
    )
  )
  val memBlock = memModel.instantiate(params)
  backend.io.frontend     <> frontend.io.backend
  frontend.io.resetVector := io.resetVector
  io.mmu                  <> frontend.io.mmu
  io.l2                   <> frontend.io.l2
  backend.io.platform     := io.platform
  memBlock.foreach(_.io.mem <> backend.io.mem)
  io.mem.foreach(_ <> backend.io.mem)
  io.debug                := backend.io.debug
  io.simProbe.zip(backend.io.simProbe).foreach { case (sink, source) => sink := source }
  io.mmuContext.zip(backend.io.mmuContext).foreach { case (sink, source) => sink := source }
}

object FrontendBackendMain extends App {
  val (memoryOptions, executionOptions) = args.drop(1).partition(_.startsWith("--mem="))
  require(memoryOptions.length <= 1, "specify --mem only once")
  val memory                            =
    memoryOptions.headOption.map(x => MemModel.parse(x.stripPrefix("--mem="))).getOrElse(MemModel.SoftMemDpi())
  ChiselStage.emitSystemVerilogFile(
    new FrontendBackend(exuModel = ExuModel.parse(executionOptions.toSeq), memModel = memory),
    Array("--target-dir", args.headOption.getOrElse("out/frontend-backend")),
  )
}
