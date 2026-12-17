// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

package ansercore

import chisel3._
import ansercore.backend.{Backend, BackendDebugIO, BackendMemIO, BackendParameters}
import ansercore.backend.Bundles.BundleParams
import ansercore.backend.exu.ExuModel
import ansercore.backend.exu.csr.CsrPlatformIO
import ansercore.frontend.Frontend
import ansercore.frontend.ifu.icache.ICacheL2IO
import circt.stage.ChiselStage

/** Direct composition; translation, instruction memory and the LSU are supplied by the system. */
class FrontendBackend(
  val params:   BundleParams = BundleParams(),
  val exuModel: ExuModel     = ExuModel.Stub,
) extends Module {
  val io       = IO(new Bundle {
    val resetVector = Input(UInt(BackendParameters.pcWidth.W))
    val mmu         = new FrontendMMUIO
    val l2          = new ICacheL2IO
    val platform    = Input(new CsrPlatformIO)
    val mem         = new BackendMemIO(params)
    val debug       = Output(new BackendDebugIO(params))
  })
  val frontend = Module(new Frontend)
  val backend  = Module(new Backend(params, exuModel = exuModel))
  backend.io.frontend     <> frontend.io.backend
  frontend.io.resetVector := io.resetVector
  io.mmu                  <> frontend.io.mmu
  io.l2                   <> frontend.io.l2
  backend.io.platform     := io.platform
  io.mem                  <> backend.io.mem
  io.debug                := backend.io.debug
}

object FrontendBackendMain extends App {
  ChiselStage.emitSystemVerilogFile(
    new FrontendBackend(exuModel = ExuModel.parse(args.drop(1).toSeq)),
    Array("--target-dir", args.headOption.getOrElse("out/frontend-backend")),
  )
}
