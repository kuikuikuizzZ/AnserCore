// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

package ansercore.sim

import ansercore.backend.Bundles.BundleParams
import ansercore.mem.softMem.SoftMemDpiLayout
import chisel3.RawModule
import circt.stage.ChiselStage
import java.nio.file.{Files, Paths}

object SimMain extends App {
  val target                 = Paths.get(args.headOption.getOrElse("out/sim/rtl"))
  val params                 = BundleParams()
  Files.createDirectories(target)
  Files.writeString(target.resolve("softmem_layout.hpp"), SoftMemDpiLayout.header(params))
  require(args.drop(2).forall(_ == "--no-monitor"), "unexpected simulation option")
  val monitor                = !args.contains("--no-monitor")
  private def top: RawModule = args.lift(1).getOrElse("AmSimTop") match {
    case "BackendSimTop"         => new BackendSimTop(params)
    case "FrontendBackendSimTop" => new FrontendBackendSimTop(params, monitor)
    case "AmSimTop"              => new AmSimTop(params, monitor)
    case name                    => throw new IllegalArgumentException(s"unknown simulation top $name")
  }
  probe.ProbeModule.reset()
  ChiselStage.emitSystemVerilogFile(top, Array("--target-dir", target.toString))
  probe.ProbeModule.collect("dut", target.toString)
}
