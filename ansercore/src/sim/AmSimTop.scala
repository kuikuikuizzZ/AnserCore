// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

package ansercore.sim

import ansercore.backend.Bundles.BundleParams
import chisel3._

/** AM and Linux share this platform. All retirement events stay inside the backend. */
class AmSimTop(p: BundleParams = BundleParams(), monitor: Boolean = true) extends FrontendBackendSimTop(p, monitor) {
  val mtime = IO(Input(UInt(64.W)))
  val meip  = IO(Input(Bool()))
  val seip  = IO(Input(Bool()))
  core.io.platform.meip       := meip
  core.io.platform.seip       := seip
  core.io.platform.time.valid := true.B
  core.io.platform.time.bits  := mtime
}
