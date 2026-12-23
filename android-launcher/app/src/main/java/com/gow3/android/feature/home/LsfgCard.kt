package com.gow3.android.feature.home

import android.content.Context
import android.net.Uri
import android.widget.Toast
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.gow3.android.R
import com.gow3.android.ui.components.LauncherColors
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.io.File
import java.io.FileOutputStream

@Composable
internal fun LsfgCard(
    ini: Map<String, String>,
    save: (String, String) -> Unit,
) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    val dllFile = remember { File(context.filesDir, "gow3port/Lossless.dll") }
    val qnnDir = remember { File(context.filesDir, "gow3port/arm64/qnn") }
    var dllPresent by remember { mutableStateOf(dllFile.isFile && dllFile.length() > 0L) }
    var dllSizeMb by remember { mutableStateOf(formatSizeMb(dllFile)) }
    var busy by remember { mutableStateOf(false) }

    val qnnReady = remember {
        File(qnnDir, "libQnnHtp.so").isFile &&
            File(qnnDir, "libQnnHtpPrepare.so").isFile &&
            (File(qnnDir, "adsp/libQnnHtpV79Skel.so").isFile || File(qnnDir, "libQnnHtpV79Skel.so").isFile) &&
            File(qnnDir, "fsr411_full/performance").isDirectory
    }
    val qnnLiteReady = remember {
        File(qnnDir, "libQnnHtp.so").isFile &&
            File(qnnDir, "fsr412_lite").isDirectory
    }

    val enabled = ini["lsfg_enabled"]?.trim() == "1"
    val multiplier = ini["lsfg_multiplier"]?.trim().takeIf { it in setOf("2", "3", "4") } ?: "2"
    val flowScale = ini["lsfg_flow_scale"]?.trim().takeIf { it in setOf("0.25", "0.5", "0.75", "1", "1.0") } ?: "1.0"
    val hdr = ini["lsfg_hdr"]?.trim() == "1"

    val picker = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri != null) {
            busy = true
            scope.launch {
                val ok = withContext(Dispatchers.IO) { importLosslessDll(context, uri, dllFile) }
                busy = false
                if (ok) {
                    dllPresent = dllFile.isFile && dllFile.length() > 0L
                    dllSizeMb = formatSizeMb(dllFile)
                    Toast.makeText(context, context.getString(R.string.lsfg_import_success), Toast.LENGTH_SHORT).show()
                } else {
                    Toast.makeText(context, context.getString(R.string.lsfg_import_failed), Toast.LENGTH_SHORT).show()
                }
            }
        }
    }

    Column(
        modifier = Modifier
            .padding(top = 12.dp)
            .fillMaxWidth()
            .clip(RoundedCornerShape(14.dp))
            .background(LauncherColors.surface)
            .border(BorderStroke(1.dp, LauncherColors.gold.copy(alpha = 0.5f)), RoundedCornerShape(14.dp))
            .padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(10.dp),
    ) {
        Text(
            stringResource(R.string.lsfg_card_title),
            color = LauncherColors.gold,
            fontFamily = FontFamily.Serif,
            fontSize = 11.sp,
            fontWeight = FontWeight.Bold,
            letterSpacing = 0.8.sp,
        )
        Text(
            if (dllPresent) stringResource(R.string.lsfg_dll_ready_fmt, dllSizeMb)
            else stringResource(R.string.lsfg_dll_missing),
            color = if (dllPresent) LauncherColors.textPrimary else LauncherColors.textMuted,
            fontSize = 13.sp,
            fontWeight = FontWeight.SemiBold,
        )
        Text(
            when {
                qnnReady -> stringResource(R.string.qnn_status_full_ready)
                qnnLiteReady -> stringResource(R.string.qnn_status_lite_ready)
                else -> stringResource(R.string.qnn_status_missing)
            },
            color = if (qnnReady || qnnLiteReady) LauncherColors.textPrimary else LauncherColors.textMuted,
            fontSize = 12.sp,
        )
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            TextButton(
                enabled = !busy,
                onClick = {
                    try {
                        picker.launch(arrayOf("*/*"))
                    } catch (_: Exception) {
                        Toast.makeText(context, context.getString(R.string.lsfg_import_failed), Toast.LENGTH_SHORT).show()
                    }
                },
            ) {
                Text(
                    stringResource(if (busy) R.string.lsfg_importing else R.string.lsfg_import_dll),
                    color = LauncherColors.gold,
                    fontWeight = FontWeight.SemiBold,
                )
            }
        }
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Text(stringResource(R.string.lsfg_enabled_label), color = LauncherColors.textMuted, fontSize = 13.sp)
            Switch(
                checked = enabled,
                onCheckedChange = { save("lsfg_enabled", if (it) "1" else "0") },
            )
        }
        DropdownSettingRow(
            label = stringResource(R.string.lsfg_multiplier_label),
            current = "${multiplier}x",
            options = listOf("2" to "2x", "3" to "3x", "4" to "4x"),
            onSelect = { save("lsfg_multiplier", it) },
        )
        DropdownSettingRow(
            label = stringResource(R.string.lsfg_flow_scale_label),
            current = flowScale,
            options = listOf("0.25" to "0.25", "0.5" to "0.5", "0.75" to "0.75", "1.0" to "1.0"),
            onSelect = { save("lsfg_flow_scale", it) },
        )
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Text(stringResource(R.string.lsfg_hdr_label), color = LauncherColors.textMuted, fontSize = 13.sp)
            Switch(
                checked = hdr,
                onCheckedChange = { save("lsfg_hdr", if (it) "1" else "0") },
            )
        }
        Text(
            stringResource(R.string.lsfg_card_hint),
            color = LauncherColors.textMuted,
            fontSize = 11.sp,
            lineHeight = 16.sp,
        )
    }
}

@Composable
private fun DropdownSettingRow(
    label: String,
    current: String,
    options: List<Pair<String, String>>,
    onSelect: (String) -> Unit,
) {
    var expanded by remember { mutableStateOf(false) }
    Row(
        modifier = Modifier.fillMaxWidth(),
        horizontalArrangement = Arrangement.SpaceBetween,
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Text(label, color = LauncherColors.textMuted, fontSize = 13.sp)
        Box {
            Text(
                "$current  ▾",
                color = LauncherColors.textPrimary,
                fontSize = 13.sp,
                fontWeight = FontWeight.SemiBold,
                modifier = Modifier
                    .clip(RoundedCornerShape(8.dp))
                    .background(LauncherColors.navSurface)
                    .border(BorderStroke(1.dp, LauncherColors.gold.copy(alpha = 0.35f)), RoundedCornerShape(8.dp))
                    .clickable { expanded = true }
                    .padding(horizontal = 12.dp, vertical = 8.dp),
            )
            DropdownMenu(expanded = expanded, onDismissRequest = { expanded = false }) {
                options.forEach { (value, display) ->
                    DropdownMenuItem(
                        text = { Text(display) },
                        onClick = {
                            expanded = false
                            onSelect(value)
                        },
                    )
                }
            }
        }
    }
}

private fun formatSizeMb(file: File): String =
    if (file.isFile) String.format("%.2f MB", file.length() / (1024.0 * 1024.0)) else "0 MB"

private fun importLosslessDll(context: Context, uri: Uri, dest: File): Boolean {
    val tmp = File(dest.path + ".tmp")
    return try {
        dest.parentFile?.mkdirs()
        val input = context.contentResolver.openInputStream(uri) ?: return false
        input.use { src ->
            FileOutputStream(tmp).use { out ->
                src.copyTo(out)
                out.flush()
            }
        }
        if (tmp.length() < 64L) {
            tmp.delete()
            return false
        }
        if (dest.exists()) dest.delete()
        if (!tmp.renameTo(dest)) {
            tmp.copyTo(dest, overwrite = true)
            tmp.delete()
        }
        dest.isFile && dest.length() > 0L
    } catch (_: Exception) {
        tmp.delete()
        false
    }
}
