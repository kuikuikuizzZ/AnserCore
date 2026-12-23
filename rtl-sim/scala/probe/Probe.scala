// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

package probe

import chisel3._

import scala.collection.mutable

// Turns one ProbeBundle into a DPI black box. The wrapper chooses kind, sink,
// and the Verilog module prefix. This object does not know about difftest.
object ProbeModule {
  private val registry = new ThreadLocal[mutable.LinkedHashMap[String, ProbeSpec]] {
    override def initialValue() = mutable.LinkedHashMap.empty[String, ProbeSpec]
  }
  private def specs    = registry.get()
  def reset(): Unit    = registry.remove()

  def apply[T <: ProbeBundle](
    gen:       T,
    kind:      String,
    sink:      String,
    extPrefix: String,
    dontCare:  Boolean = false,
    delay:     Int     = 0,
  ): T = {
    require(delay >= 0, "negative probe delay")
    require(
      Seq(kind, sink, extPrefix, gen.desiredModuleName, gen.desiredCppName)
        .forall(_.matches("[a-zA-Z_][a-zA-Z_0-9]*")),
      "invalid probe identifier",
    )
    val probe = Wire(gen)
    probe.suggestName(gen.desiredCppName)
    if (dontCare) {
      probe := DontCare
      probe.elements.get("valid").foreach {
        case valid: Bool => valid := false.B
        case _           =>
      }
    }

    var delayed: T = probe
    for (_ <- 0 until delay) {
      delayed = RegNext(delayed, 0.U.asTypeOf(delayed))
    }

    val hw      = ProbeDpi.flatten(delayed)
    // valid is ProbeExt.enable. Delay shifts it with the data. It is not a word.
    val payload = hw.filterNot(_._1 == "valid")
    require(
      payload.nonEmpty && payload.length <= ProbeDpi.maxWords,
      s"${gen.desiredCppName} has ${payload.length} words; limit is ${ProbeDpi.maxWords}",
    )
    val spec    = ProbeSpec(
      kind,
      sink,
      extPrefix,
      gen.desiredModuleName,
      gen.desiredCppName,
      payload.map { case (name, data) => ProbeField(name, data.getWidth) },
    )
    val key     = s"$kind.${spec.moduleName}"
    specs.get(key).foreach { old =>
      require(old == spec, s"$key changed")
    }
    specs += key -> spec
    ProbeExt.attach(spec, hw, delay, dontCare)
    probe
  }

  // Writes probes.cpp and one Verilog black box per probe type.
  def collect(cpu: String, outDir: String = "build/generated-src"): Unit =
    try ProbeFiles.write(cpu, specs.values.toSeq, outDir)
    finally reset()
}
