// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

package probe

import chisel3._

// One flattened field, in the order the DPI call passes it.
case class ProbeField(name: String, width: Int)

// kind selects the generated function prefix. sink is the C function that
// owns the queue. extPrefix is the Verilog black-box name prefix.
case class ProbeSpec(
  kind:       String,
  sink:       String,
  extPrefix:  String,
  moduleName: String,
  cppName:    String,
  fields:     Seq[ProbeField],
)

object ProbeDpi {
  val maxWords = 160

  def flatten(data: Data): Seq[(String, Data)] = {
    def walk(name: String, node: Data): Seq[(String, Data)] = node match {
      case _: Bool        => Seq(name -> node)
      case _: UInt        => Seq(name -> node)
      case vec: Vec[_]    =>
        vec.zipWithIndex.flatMap { case (elem, index) =>
          walk(s"${name}_$index", elem)
        }
      case bundle: Bundle =>
        // elements is reversed from source order. Put the source order back.
        bundle.elements.toSeq.reverse.flatMap { case (child, elem) =>
          val next = if (name.isEmpty) child else s"${name}_$child"
          walk(next, elem)
        }
      case _              =>
        throw new IllegalArgumentException(
          s"probe field $name must be Bool, UInt, Vec, or Bundle"
        )
    }
    val fields                                              = walk("", data)
    require(fields.map(_._1).distinct.size == fields.size, "ambiguous flattened probe names")
    fields.foreach { case (name, node) =>
      require(name.matches("[a-zA-Z_][a-zA-Z_0-9]*"), "invalid probe field name")
      require(!Set("clock", "enable", "name", "words", "decode")(name), s"reserved probe field $name")
      require(name != "valid" || node.isInstanceOf[Bool], "valid must be Bool")
      require(node.getWidth >= 1 && node.getWidth <= 64, s"$name wider than 64")
    }
    fields
  }

  def svType(width: Int): String = width match {
    case 1            => "bit"
    case w if w <= 8  => "byte unsigned"
    case w if w <= 16 => "shortint unsigned"
    case w if w <= 32 => "int unsigned"
    case _            => "longint unsigned"
  }

  def cType(width: Int): String = width match {
    case w if w <= 8  => "unsigned char"
    case w if w <= 16 => "unsigned short"
    case w if w <= 32 => "unsigned int"
    case _            => "unsigned long long"
  }

  def functionName(spec: ProbeSpec): String =
    s"v_${spec.kind}_${spec.moduleName}"

  def extName(spec: ProbeSpec): String =
    s"${spec.extPrefix}${spec.moduleName}"

  // Verilog black box. Port names match the Chisel IO: clock, enable, then
  // each field. The DPI call happens on this module's clock.
  def verilog(spec: ProbeSpec): String = {
    val args     = spec.fields.map(f => s"input [${f.width - 1}:0] ${f.name}")
    val ports    = Seq("input clock", "input enable") ++ args
    val call     = spec.fields
      .map { f =>
        val bits = Seq(1, 8, 16, 32, 64).find(_ >= f.width).get
        if (bits == f.width) f.name else s"$bits'($$unsigned(${f.name}))"
      }
      .mkString(", ")
    val declArgs = spec.fields.map(f => s"input ${svType(f.width)} ${f.name}")
    s"""import "DPI-C" function void ${functionName(spec)}(
       |  ${declArgs.mkString(",\n  ")}
       |);
       |module ${extName(spec)}(
       |  ${ports.mkString(",\n  ")}
       |);
       |  always @(posedge clock) begin
       |    if (enable)
       |      ${functionName(spec)}($call);
       |  end
       |endmodule
       |""".stripMargin
  }

  def cpp(spec: ProbeSpec): String = {
    val args  = spec.fields.map(f => s"${cType(f.width)} ${f.name}")
    val words = spec.fields.zipWithIndex.map { case (f, i) =>
      s"  words[$i] = ${f.name};"
    }
    s"""extern "C" void ${functionName(spec)}(
       |    ${args.mkString(",\n    ")}) {
       |  uint64_t words[${spec.fields.length}];
       |${words.mkString("\n")}
       |  ${spec.sink}("${spec.cppName}", words, ${spec.fields.length});
       |}
       |""".stripMargin
  }
}

// Black box instantiated next to the probe. It does not add a port to the CPU.
class ProbeExt(spec: ProbeSpec) extends ExtModule {
  override def desiredName: String = ProbeDpi.extName(spec)

  val clock  = IO(Input(Clock()))
  val enable = IO(Input(Bool()))
  val fields = spec.fields.map { field =>
    val port = IO(Input(UInt(field.width.W)))
    port.suggestName(field.name)
    field.name -> port
  }

  setInline(s"${desiredName}.sv", ProbeDpi.verilog(spec))
}

object ProbeExt {
  def attach(spec: ProbeSpec, hw: Seq[(String, Data)], delay: Int, disabled: Boolean): Unit = {
    val ext = Module(new ProbeExt(spec))
    ext.clock := Module.clock
    val valid = hw.collectFirst { case ("valid", data: Bool) => data }
    val live  = (0 until delay).foldLeft(true.B: Bool)((v, _) => RegNext(v, false.B))
    ext.enable := valid.getOrElse(true.B) && live && !Module.reset.asBool && !disabled.B
    ext.fields.foreach { case (name, port) =>
      val src = hw.collectFirst { case (`name`, data) => data }.get
      port := src.asUInt
    }
  }
}

object ProbeFiles {
  def write(cpu: String, specs: Seq[ProbeSpec], outDir: String): Unit = {
    val dir      = java.nio.file.Paths.get(outDir)
    java.nio.file.Files.createDirectories(dir)
    require(specs.map(ProbeDpi.extName).distinct.size == specs.size, "duplicate probe module")
    require(specs.map(ProbeDpi.functionName).distinct.size == specs.size, "duplicate probe symbol")
    require(specs.map(s => s.sink -> s.cppName).distinct.size == specs.size, "ambiguous probe sink event")
    val manifest = dir.resolve("probe_files.txt")
    val current  = specs.map(s => s"${ProbeDpi.extName(s)}.sv")
    // Only remove names emitted by this generator during a previous elaboration.
    if (java.nio.file.Files.exists(manifest)) {
      java.nio.file.Files.readAllLines(manifest).forEach { name =>
        if (name.matches("[a-zA-Z_][a-zA-Z_0-9]*[.]sv") && !current.contains(name))
          java.nio.file.Files.deleteIfExists(dir.resolve(name))
      }
    }
    java.nio.file.Files.writeString(manifest, current.map(_ + "\n").mkString)
    val layout   = new StringBuilder
    layout ++= "#pragma once\n#include <cstdint>\nnamespace probe_layout {\n"
    specs.foreach { spec =>
      layout ++= s"namespace ${spec.kind} { struct ${spec.moduleName} {\n"
      layout ++= s"""  static constexpr const char *name = "${spec.cppName}";\n"""
      layout ++= s"  static constexpr int words = ${spec.fields.size};\n"
      spec.fields.foreach(f => layout ++= s"  uint64_t ${f.name};\n")
      val init = spec.fields.indices.map(i => s"data[$i]").mkString(", ")
      layout ++= s"  static ${spec.moduleName} decode(const uint64_t *data) { return {$init}; }\n}; }\n"
    }
    layout ++= "}\n"
    java.nio.file.Files.writeString(dir.resolve("probe_layout.hpp"), layout.result())

    val cpp = new StringBuilder
    cpp ++= s"// Generated by ProbeModule.collect for $cpu. Do not edit.\n"
    cpp ++= "#include <cstdint>\n\n"
    specs.map(_.sink).distinct.foreach { sink =>
      cpp ++=
        s"""extern "C" void $sink(const char* name, const uint64_t* words, int nwords);\n"""
    }
    cpp ++= "\n"
    specs.foreach { spec =>
      cpp ++= ProbeDpi.cpp(spec)
      cpp ++= "\n"
      val sv = dir.resolve(s"${ProbeDpi.extName(spec)}.sv")
      java.nio.file.Files.writeString(sv, ProbeDpi.verilog(spec))
    }
    java.nio.file.Files.writeString(dir.resolve("probes.cpp"), cpp.result())
  }
}
