// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

package monitor

import chisel3._
import _root_.probe.ProbeBundle

// Per-lane events carry the lane explicitly. DPI scheduling order is unspecified.
class IntWritebackEvent extends ProbeBundle {
  val valid = Bool()
  val lane  = UInt(8.W)
  val pdest = UInt(8.W)
  val data  = UInt(64.W)
}

class RabCommitEvent extends ProbeBundle {
  val valid = Bool()
  val lane  = UInt(8.W)
  val ldest = UInt(8.W)
  val pdest = UInt(8.W)
  val rfWen = Bool()
  val fpWen = Bool()
}

class RetireEvent extends ProbeBundle {
  val valid        = Bool()
  val commitMask   = UInt(64.W)
  val retireCount  = UInt(32.W)
  val destinations = UInt(32.W)
  val pcValid      = Bool()
  val pc           = UInt(64.W)
}

class TrapEvent extends ProbeBundle {
  val valid       = Bool()
  val isInterrupt = Bool()
  val cause       = UInt(8.W)
  val pc          = UInt(64.W)
  val tval        = UInt(64.W)
}

class RedirectEvent extends ProbeBundle {
  val valid       = Bool()
  val target      = UInt(64.W)
  val fetchAction = UInt(8.W)
  val mispredict  = Bool()
  val replay      = Bool()
}

class FenceEvent extends ProbeBundle {
  val valid  = Bool()
  val fenceI = Bool()
}

class RobStatusEvent extends ProbeBundle {
  val head       = UInt(32.W)
  val occupancy  = UInt(32.W)
  val pendingWB  = UInt(32.W)
  val rabPending = UInt(32.W)
  val headValid  = Bool()
  val headWfi    = Bool()
  val recovering = Bool()
  val minstret   = UInt(64.W)
  val mcause     = UInt(64.W)
  val mepc       = UInt(64.W)
  val mtval      = UInt(64.W)
}
