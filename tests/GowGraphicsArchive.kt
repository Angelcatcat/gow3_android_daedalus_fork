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
    println("PASS: graphics summary and full raw log")
}
