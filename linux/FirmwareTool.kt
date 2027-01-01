package droidmony.linux

import droidmony.*
import java.io.File
import java.io.RandomAccessFile
import java.nio.file.Files
import java.security.MessageDigest

private fun digest(bytes: ByteArray): String =
    MessageDigest.getInstance("SHA-256").digest(bytes).joinToString("") { "%02x".format(it) }

// Use Droidmony's vendor catalogue, resumable download and partition verification.
// Stage a pristine tree here. Runtime files go in a separate, disposable instance.
fun main(args: Array<String>) {
    if (args.size==4 && args[0]=="board") {
        // A profile is provisioned once. Keep the emulated serial stable
        // and use Droidmony's own launcher code for the actual command line.
        val profile=File(args[1]).canonicalFile
        val root=File(args[2]).canonicalFile
        val board=File(args[3]).canonicalFile
        require(profile.isDirectory && root.isDirectory && board.isDirectory && board.list()?.isEmpty()==true)
        require(!profile.startsWith(root) && !root.startsWith(profile) &&
                !board.startsWith(root) && !root.startsWith(board) &&
                !board.startsWith(profile) && !profile.startsWith(board)) {
            "Keep the virtual board, firmware and profile separate"
        }
        val saved=File(profile,"virtual-pc")
        val version=File(profile,"board-version")
        require(!Files.isSymbolicLink(saved.toPath()) && !Files.isSymbolicLink(version.toPath()))
        if (version.exists()) {
            require(version.isFile && version.length()==2L && version.readText()=="1\n" && saved.isFile) {
                "Existing virtual board is incomplete"
            }
        }
        if (Files.notExists(saved.toPath())) {
            require(!File(profile,"data").exists() && !File(profile,"msh_tee").exists()) {
                "Do not replace a PC's existing identity"
            }
            Files.writeString(saved.toPath(),Identity.serial()+"\n",java.nio.file.StandardOpenOption.CREATE_NEW)
        }
        require(saved.isFile && saved.length()==17L)
        val serial=saved.readText().trim()
        require(Regex("DRMY[0-9A-HJ-NP-Z]{12}").matches(serial)) { "Invalid virtual PC profile" }
        if (Files.notExists(version.toPath()))
            Files.writeString(version.toPath(),"1\n",java.nio.file.StandardOpenOption.CREATE_NEW)
        val conf=Settings()
        conf[Identity.SERIAL]=serial
        val models=File(root,"sys_prod/variant/hw_oem")
        val variants=models.listFiles().orEmpty().filter {
            it.name!="factory" && File(it,"etc/param/hw_defaults.para").isFile
        }.associate { it.name to File(it,"etc/param/hw_defaults.para").readText() }
        val model=Identity.variant(variants,conf)
        val country=if (File(root,"cust/hw/cn").isDirectory) "hw/cn" else ""
        val zone=java.util.TimeZone.getDefault().id
        require(Regex("[a-zA-Z0-9_+./:-]{1,64}").matches(zone))
        val original=File("overlay/cmdline").readText()
        fun write(path: String,value: String) {
            val file=File(board,path)
            file.parentFile.mkdirs()
            Files.writeString(file.toPath(),value,java.nio.file.StandardOpenOption.CREATE_NEW)
        }
        write(".fake/proc/cmdline",Identity.cmdline(original,conf,zone,model,country))
        write(".fake/proc/dsmm/dsl",Identity.first(variants[model].orEmpty(),conf))
        write("dev/msh/zone",zone+"\n")
        return
    }
    if (args.size==2 && args[0]=="provision") {
        // Only create a new device. Chip.provision uses a .new staging area.
        val dir=File(args[1]).absoluteFile
        require(dir.name=="msh_tee" && dir.parentFile.isDirectory)
        for (path in listOf(dir, File("$dir.new")))
            require(Files.notExists(path.toPath(), java.nio.file.LinkOption.NOFOLLOW_LINKS))
        Chip.provision(dir)
        return
    }
    require(args.size == 3) { "extract ZIP DESTINATION | loader ROOT OUTPUT" }
    when (args[0]) {
        "loader" -> {
            // Same ABI as the Android build. Read the vendor file, write only to a new layer.
            val rel = "system/lib/ld-musl-aarch64.so.1"
            val src = File(args[1], rel)
            val out = File(args[2])
            require(!out.exists() && out.mkdirs()) { "Use a new layer directory" }
            val dst = File(out, rel)
            check(dst.parentFile.mkdirs())
            val entry = File("build/linux/guest/msh.entry").readText().trim().toLong(16)
            val calls = Regex("""X\((\d+)\)""").findAll(File("runtime/calls.h").readText())
                .map { it.groupValues[1].toInt() }.toSet()
            require(calls.contains(221) && calls.contains(56))
            val stock = src.readBytes()
            val (loader, stubs) = Firmware.library(stock.copyOf(), entry, calls)
            check(stubs.size > 24)
            dst.writeBytes(loader)
            dst.setExecutable(true, true)
            File("$dst.stubs").writeBytes(stubs)
            File(out, ".dm-loader").writeText(listOf("1", entry.toString(16),
                digest(File("runtime/calls.h").readBytes()), digest(stock),
                digest(loader), digest(stubs)).joinToString("\n", postfix="\n"))
            println("Loader layer for ${entry.toString(16)} with ${calls.size} calls")
        }
        "extract" -> {
            val out = File(args[2]).absoluteFile
            val root = File(out, "root")
            val image = File("build/linux/image").absoluteFile
            require(image.canExecute())
            require(!out.exists() && root.mkdirs()) { "Use a new destination" }
            RandomAccessFile(args[1], "r").use { zip ->
                val src = FileSource(zip.channel)
                val pack = Firmware.look(src)
                println("${pack.model} ${pack.version}")
                Firmware.unpack(src, pack, out, {}) { name, f ->
                    println("Verified $name ${f.length()} bytes")
                    if (name.startsWith("updater")) {
                        Firmware.ramdisk(f, File(out, "recovery").also { it.mkdirs() })
                    } else {
                        val system = name == "system"
                        val rc = ProcessBuilder(image.path, f.path, if (system) "system" else "",
                            if (system) "" else "/$name", root.path,
                            "/sys_prod/variant/region_comm/china/ai_model/llm").inheritIO().start().waitFor()
                        check(rc == 0) { "$name extraction failed ($rc)" }
                    }
                    check(f.delete())
                }
                check(File(root, "system/bin/sh").exists() || java.nio.file.Files.isSymbolicLink(File(root, "system/bin/sh").toPath()))
                File(out, "extracted").writeText("${pack.model} ${pack.version}\n")
            }
        }
        else -> error("Unknown command")
    }
}
