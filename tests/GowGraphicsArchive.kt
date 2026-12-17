package com.gow3.android.data

import java.io.File
import java.util.zip.ZipFile

fun main(args: Array<String>) {
    val logs = File(args[0], "logs").apply { mkdirs() }
    val log = File(logs, "android-game.log")
    val zip = File(args[0], "archive.zip")
    log.writeText("GOW2018 GPU: dynamic constants=1\n" +
        "GOW2018 SRT: hash=0x1234 indexed=3 unresolved=1 retries=2\n" +
        "GOW2018 bind: window=0 kind=empty-buffer stage=vertex hash=0x1234\n" +
        "GOW2018 window: id=0 emptyBuf=1\nFrame stats: 30 FPS\n")
    LogArchive.pack(logs, zip)
    ZipFile(zip).use { z ->
        val summary = z.getInputStream(z.getEntry("logs/graphics-summary.txt")).bufferedReader().readText()
        check(summary.contains("indexed=3 unresolved=1") && summary.contains("stage=vertex"))
        check(summary.contains("frameReports=1 lastSrt=0x1234"))
        check(summary.contains("30 FPS") && summary.contains("emptyBuf=1"))
        check(z.getInputStream(z.getEntry("logs/android-game.log")).bufferedReader().readText() == log.readText())
    }
    log.writeText("GOW2018 profile: base=r10\nRuntime: SystemService: splash screen hidden\n" +
        "GOW2018 SRT: hash=0x5a56eda4 indexed=0 unresolved=54 retries=1\nGPU SetQueueReg\n")
    LogArchive.pack(logs, zip)
    ZipFile(zip).use { z ->
        val summary = z.getInputStream(z.getEntry("logs/graphics-summary.txt")).bufferedReader().readText()
        check(summary.contains("lastStage=shader processing frameReports=0 lastSrt=0x5a56eda4"))
        check(summary.contains("Last log line | GPU SetQueueReg"))
    }
    val capture = File(logs, "gpu-capture").apply { mkdirs() }
    File(capture, "1.raw").writeBytes(byteArrayOf(1, 2, 3))
    val legacy = File(logs, "gpu-capture-r17").apply { mkdirs() }
    File(legacy, "passes.txt").writeText("trace")
    File(legacy, "complete.txt").writeText("grids=51")
    repeat(51) { File(legacy, "${it+1}.raw").writeBytes(ByteArray(96*54*4)) }
    log.writeText("GOW2018 profile: turnip=1\nGOW2018: PRT guard base=0x2100000000\n" +
        "GOW2018: batch failure 0/1 address=0x5918800000\nHost fault (signal 11)\nExit 139\n")
    LogArchive.pack(logs, zip)
    ZipFile(zip).use { z ->
        val summary = z.getInputStream(z.getEntry("logs/graphics-summary.txt")).bufferedReader().readText()
        check(summary.contains("Host fault") && summary.contains("0x5918800000"))
        check(z.entries().asSequence().none { it.name.contains("gpu-capture") })
        check(z.getEntry("logs/capture-inventory.txt") == null)
    }
    File(capture, "capture.pending").writeText("manual")
    LogArchive.pack(logs, zip, includeGpu = true)
    ZipFile(zip).use { z ->
        check(z.getEntry("logs/gpu-capture/capture.pending") == null)
        check(z.getEntry("logs/gpu-capture/1.raw").size == 3L)
        check(z.getEntry("logs/gpu-capture-r17/51.raw") == null)
        val inventory = z.getInputStream(z.getEntry("logs/capture-inventory.txt")).bufferedReader().readText()
        check(!inventory.contains("gpu-capture-r17") && inventory.contains("gpu-capture raw=1"))
    }
    LogArchive.pack(logs, zip)
    ZipFile(zip).use { z -> check(z.getEntry("logs/gpu-capture/1.raw") == null) }
    check(File(legacy, "51.raw").isFile && File(capture, "1.raw").isFile)
    println("PASS: graphics summary, logs only, opt-in capture, no legacy attachments")
}
