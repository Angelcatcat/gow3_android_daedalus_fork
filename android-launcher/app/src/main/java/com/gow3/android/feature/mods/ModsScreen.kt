package com.gow3.android.feature.mods

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.gow3.android.R
import com.gow3.android.data.Gow3Ini
import com.gow3.android.ui.components.LauncherColors
import com.gow3.android.ui.components.ScreenColumn
import java.io.File

@Composable
internal fun ModsScreen() {
    val context = LocalContext.current
    val pt = context.resources.configuration.locales[0].language == "pt"
    fun tr(br: String, en: String) = if (pt) br else en
    val config = remember(context) { File(context.filesDir, "gow3port/gow3.ini") }
    var ini by remember { mutableStateOf(Gow3Ini.read(config)) }
    var failed by remember { mutableStateOf(false) }
    fun save(changes: Map<String,String>) {
        failed = !Gow3Ini.write(config,changes)
        if (!failed) ini = ini + changes
    }
    val res = ini["render_resolution"] ?: "720p"
    val fps = ini["fps_limit"] ?: "60"
    val shadows = ini["gow2018_shadows"] ?: "sun"
    val fogOff = ini["gow2018_fog_off"] != "0"
    val low = ini["gow2018_low"] == "1"
    val colors = LauncherColors
    ScreenColumn {
        Text("Bachata S4  ·  0.2.8", color=colors.textPrimary, fontSize=22.sp, fontWeight=FontWeight.Bold)
        Text("GOD OF WAR   /   CUSA07408   ·   01.35",color=colors.gold,fontSize=12.sp)
        Text(tr("Correção de memória de 39 bits sempre ativa. O jogo usa o novo endereço após validar o eboot.",
            "The 39-bit memory fix is always on. The new address is applied after eboot validation."),color=colors.textMuted)
        Toggle(tr("Filtrar efeitos translúcidos", "Filter translucent effects"), ini["gow2018_filter_alpha"] != "0") {
            save(mapOf("gow2018_filter_alpha" to if(it) "1" else "0"))
        }
        Toggle(tr("Filtrar efeitos aditivos", "Filter additive effects"), ini["gow2018_filter_add"] != "0") {
            save(mapOf("gow2018_filter_add" to if(it) "1" else "0"))
        }
        Toggle(tr("Filtrar faixas na cena", "Filter scene streaks"), ini["gow2018_filter_geometry"] != "0") {
            save(mapOf("gow2018_filter_geometry" to if(it) "1" else "0"))
        }
        Text(tr("Os filtros podem ocultar partículas. Reinicie o jogo após alterar.",
            "Filters may hide particles. Restart the game after changes."), color=colors.textMuted)
        Toggle(tr("Driver importado · iniciar sem cache de pipelines", "Imported driver · start without pipeline caches"), ini["gow2018_cold_boot"] == "1") {
            save(mapOf("gow2018_cold_boot" to if(it) "1" else "0"))
        }
        Text(tr("Para falhas ao abrir o jogo. Usa um compilador e pode causar engasgos. Reinicie o jogo.",
            "For startup crashes. Uses one compiler worker and may cause stutter. Restart the game."), color=colors.textMuted)
        val mode = ini["gow2018_readback_mode"]?.takeIf { it in listOf("0","1","2","3","5") } ?: "1"
        Text(tr("Leitura da GPU · Readback Mode", "GPU readback mode"), color=colors.textPrimary)
        Row(Modifier.fillMaxWidth(),horizontalArrangement=Arrangement.spacedBy(5.dp)) {
            for ((v,label) in listOf("0" to tr("0 · Off","0 · Off"), "1" to "1 · Relaxed", "2" to "2 · Precise")) {
                Choice(label,mode==v,Modifier.weight(1f)) { save(mapOf("gow2018_readback_mode" to v)) }
            }
        }
        Choice(tr("3 · Equilibrado (experimental)", "3 · Balanced (experimental)"),mode=="3",Modifier.fillMaxWidth()) {
            save(mapOf("gow2018_readback_mode" to "3"))
        }
        Choice(tr("5 · Iluminação seletiva (teste)", "5 · Selective lighting (test)"),mode=="5",Modifier.fillMaxWidth()) {
            save(mapOf("gow2018_readback_mode" to "5"))
        }
        if (mode == "5") {
            val hdrPipeline = ini["gow2018_hdr_pipeline"] == "async"
            Toggle(tr("HDR A assíncrono", "Asynchronous HDR A"), hdrPipeline) {
                save(mapOf("gow2018_hdr_pipeline" to if (it) "async" else "0"))
            }
            if (hdrPipeline) {
                Text(tr("Usa só HDR A, com até um quadro de atraso. Desative para recuperar os grupos manuais. Reinicie o jogo ao alterar.",
                    "Uses HDR A alone with up to one frame of delay. Turn off to restore manual groups. Restart the game after changes."), color=colors.textMuted)
            } else {
                val mask = ini["gow2018_light_mask"]?.toIntOrNull()?.takeIf { it in 0..15 } ?: 3
                for ((bit, label) in listOf(1 to tr("HDR A · saída de 16 bytes","HDR A · 16-byte output"), 2 to tr("HDR B · buffers do modo 3","HDR B · mode 3 buffers"),
                    4 to tr("Composição HDR","HDR composition"), 8 to tr("Luz da cena","Scene lighting"))) {
                    Toggle(label, (mask and bit) != 0) { on ->
                        val updated = if (on) mask or bit else mask and bit.inv()
                        save(mapOf("gow2018_light_mask" to updated.toString()))
                    }
                }
            }
        }
        if (mode == "3") {
            Text(tr("A captura manual da GPU registra páginas copiadas e buffers dos shaders. Exporte os logs após capturar.",
                "Manual GPU capture records copied pages and shader buffers. Export logs after capture."), color=colors.textMuted)
        }
        Toggle(tr("Leitura de imagens lineares", "Readback Linear Images"), ini["gow2018_linear_images"] != "0") {
            save(mapOf("gow2018_linear_images" to if(it) "1" else "0"))
        }
        if (mode != "0" && mode != "5") {
            Toggle("Async Fault", ini["gow2018_async_fault"] == "1") {
                save(mapOf("gow2018_async_fault" to if(it) "1" else "0"))
            }
            Text(tr("A thread que acessou a memória aguarda os dados e libera a fila da GPU. Reinicie o jogo após alterar.",
                "The requesting thread waits for data while the GPU queue continues. Restart after changing."), color=colors.textMuted)
        } else if (mode == "0") {
            Text(tr("Off pode causar erros gráficos. Async Fault fica inativo.",
                "Off may cause visual errors. Async Fault is inactive."), color=colors.textMuted)
        }
        if (mode == "1" || mode == "3") {
            Toggle(tr("Leitura antecipada de buffers", "Buffer prefetch"), ini["gow2018_prefetch"] != "0") {
                save(mapOf("gow2018_prefetch" to if(it) "1" else "0"))
            }
        } else {
            Text(tr("Leitura antecipada, lotes maiores e leituras prioritárias ficam pausados fora dos modos Relaxed e Equilibrado.",
                "Prefetch, larger batches and priority reads are paused outside Relaxed and Balanced modes."),color=colors.textMuted)
        }
        Choice(tr("Restaurar leituras e testes da R26","Reset readbacks and tests to R26"),false,Modifier.fillMaxWidth()) {
            save(mapOf("gow2018_readback_mode" to "1", "gow2018_light_mask" to "3", "gow2018_hdr_pipeline" to "0", "gow2018_linear_images" to "1",
                "gow2018_async_fault" to "0", "gow2018_prefetch" to "1",
                "gow2018_inline_constants" to "1", "gow2018_defer" to "1",
                "gow2018_test_const1k" to "0", "gow2018_test_upload" to "0",
                "gow2018_test_batch4" to "0", "gow2018_test_pipe" to "0",
                "gow2018_test_labels" to "0", "gow2018_test_ib" to "0", "gow2018_test_urgent" to "0"))
        }
        Text(tr("Desempenho experimental", "Experimental performance"), color=colors.textPrimary)
        Text(tr("Desligue todos os testes para usar a GPU da R26. Altere uma opção por vez e reinicie o jogo.",
            "Turn all tests off for the R26 GPU. Change one option at a time and restart the game."), color=colors.textMuted)
        Toggle(tr("Constantes de 257 B a 1 KiB", "Constants from 257 B to 1 KiB"), ini["gow2018_test_const1k"] == "1") {
            save(mapOf("gow2018_test_const1k" to if(it) "1" else "0"))
        }
        Toggle(tr("Cópias em segundo plano a partir de 128 KiB", "Background uploads from 128 KiB"), ini["gow2018_test_upload"] == "1") {
            save(mapOf("gow2018_test_upload" to if(it) "1" else "0"))
        }
        Text(tr("Os lotes maiores e as leituras prioritárias exigem leitura antecipada.", "Larger batches and priority reads require buffer prefetch."), color=colors.textMuted)
        Toggle(tr("Até 4 leituras por lote", "Up to 4 prefetches per batch"), ini["gow2018_test_batch4"] == "1") {
            save(mapOf("gow2018_test_batch4" to if(it) "1" else "0"))
        }
        Toggle(tr("Preparação paralela de desenhos", "Parallel draw preparation"), ini["gow2018_test_pipe"] == "1") {
            save(mapOf("gow2018_test_pipe" to if(it) "1" else "0"))
        }
        if (ini["gow2018_test_pipe"] == "1") {
            Text(tr("Testes da fila paralela", "Parallel queue tests"), color=colors.textMuted)
            Toggle(tr("ReleaseMem em fila com confirmação", "Ordered ReleaseMem with confirmation"), ini["gow2018_test_labels"] == "1") {
                save(mapOf("gow2018_test_labels" to if(it) "1" else "0"))
            }
            Toggle(tr("IndirectBuffer sem espera quando seguro", "Skip safe IndirectBuffer waits"), ini["gow2018_test_ib"] == "1") {
                save(mapOf("gow2018_test_ib" to if(it) "1" else "0"))
            }
            Toggle(tr("Leituras prioritárias na fila paralela", "Priority readbacks on the parallel queue"), ini["gow2018_test_urgent"] == "1") {
                save(mapOf("gow2018_test_urgent" to if(it) "1" else "0"))
            }
        }
        Toggle(tr("Cópia direta de constantes pequenas", "Direct copy of small constants"), ini["gow2018_inline_constants"] != "0") {
            save(mapOf("gow2018_inline_constants" to if(it) "1" else "0"))
        }
        Toggle(tr("Leitura assíncrona de imagens", "Asynchronous image readback"), ini["gow2018_defer"] != "0") {
            save(mapOf("gow2018_defer" to if(it) "1" else "0"))
        }
        Toggle(tr("Turnip · Desativar LRZ", "Turnip · Disable LRZ"), ini["gow2018_depth_fix"] != "0") {
            save(mapOf("gow2018_depth_fix" to if(it) "1" else "0"))
        }
        Text(tr("Reinicie o jogo após alterar. Desligue para restaurar o modo de profundidade da R15.",
            "Restart the game after changing. Turn off to restore R15 depth behavior."), color=colors.textMuted)
        Toggle(tr("Correção de iluminação (DMA)", "Lighting fix (DMA)"), ini["gow2018_dma"] != "0") {
            save(mapOf("gow2018_dma" to if(it) "1" else "0"))
        }
        Toggle(tr("Tabelas dinâmicas de texturas", "Dynamic texture tables"), ini["gow2018_shader_tables"] != "0") {
            save(mapOf("gow2018_shader_tables" to if(it) "1" else "0"))
        }
        Text(tr("Desative para usar a leitura da R12. Reinicie o jogo após alterar.",
            "Disable for R12 reads. Restart the game after changing."), color=colors.textMuted)
        Text(tr("Perfis do Bachata","Bachata presets"),color=colors.gold,fontWeight=FontWeight.Bold)
        for ((label,mode,reduced) in listOf(
            Triple(tr("720p · Gráficos baixos","720p · Low graphics"),"720p",true),
            Triple(tr("540p · Gráficos baixos","540p · Low graphics"),"540p",true),
            Triple(tr("540p · Perfil de regressão","540p · Regression preset"),"540p",false))) {
            val profile = mapOf("render_resolution" to mode,"gow2018_fog_off" to if(reduced) "1" else "0",
                "gow2018_shadows" to if(reduced) "sun" else "all","gow2018_low" to "0","fps_limit" to "30")
            val selected = fps=="30" && res==mode && fogOff==reduced && shadows==profile["gow2018_shadows"] && !low
            Choice(label,selected,Modifier.fillMaxWidth()) { save(profile) }
        }
        Text(tr("Os perfis usam 30 FPS. Para desbloquear, ative 60 FPS abaixo. As mudanças valem ao reiniciar o jogo.",
            "Presets use 30 FPS. Enable 60 FPS below to unlock. Restart the game to apply changes."),color=colors.textMuted,fontSize=13.sp)
        Text(tr("Resolução","Resolution"),color=colors.gold)
        Row(Modifier.fillMaxWidth(),horizontalArrangement=Arrangement.spacedBy(5.dp)) {
            for (v in listOf("360p","540p","720p","native"))
                Choice(if(v=="native") "1080p" else v,res==v,Modifier.weight(1f)) { save(mapOf("render_resolution" to v)) }
        }
        Text(tr("Sombras","Shadows"),color=colors.gold)
        Row(Modifier.fillMaxWidth(),horizontalArrangement=Arrangement.spacedBy(5.dp)) {
            for ((v,label) in listOf("all" to tr("Todas","All"),"sun" to tr("Só sol","Sun only"),"off" to tr("Sem","Off")))
                Choice(label,shadows==v,Modifier.weight(1f)) { save(mapOf("gow2018_shadows" to v)) }
        }
        Toggle(tr("Desativar névoa volumétrica","Disable volumetric fog"),fogOff) { save(mapOf("gow2018_fog_off" to if(it) "1" else "0")) }
        Text(tr("Patches adicionais","Additional patches"),color=colors.gold,fontWeight=FontWeight.Bold)
        Toggle("60 FPS · illusion",fps=="60") { save(mapOf("fps_limit" to if(it) "60" else "30")) }
        Toggle(stringResource(R.string.gow2018_low),low) { save(mapOf("gow2018_low" to if(it) "1" else "0")) }
        if (failed) Text(stringResource(R.string.patch_save_failed),color=colors.gold)
        Text("Bachata S4 · illusion · TL431",color=colors.textMuted,fontSize=12.sp)
    }
}

@Composable
private fun Choice(label:String,selected:Boolean,modifier:Modifier,onClick:()->Unit) {
    Text((if(selected) "✓ " else "")+label,modifier.background(if(selected) LauncherColors.crimson else LauncherColors.navSurface,
        RoundedCornerShape(10.dp)).clickable(onClick=onClick).padding(horizontal=8.dp,vertical=13.dp),
        color=LauncherColors.textPrimary,fontSize=14.sp,fontWeight=FontWeight.SemiBold)
}

@Composable
private fun Toggle(label:String,selected:Boolean,onChange:(Boolean)->Unit) {
    Row(Modifier.fillMaxWidth(),verticalAlignment=Alignment.CenterVertically) {
        Text(label,Modifier.weight(1f),color=LauncherColors.textPrimary)
        Switch(checked=selected,onCheckedChange=onChange)
    }
}
