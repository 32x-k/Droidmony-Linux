package moe.n4tsu.ash.ui

import androidx.compose.animation.*
import androidx.compose.foundation.*
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.*
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.*
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import moe.n4tsu.ash.*
import moe.n4tsu.ash.R
import moe.n4tsu.ash.Job
import droidmony.*
import droidmony.State
import kotlinx.coroutines.*

@Composable fun DevicePage(d: Device, back: () -> Unit, go: (String) -> Unit) {
    val open = { x: String -> go("device/${d.id}/$x") }
    val l = LocalLive.current; val c = LocalContext.current; val power = rememberPower(); val g = l.stage(d.id); val s = l.states[d.id]
    val version by produceState("", d.id, d.conf) { value = withContext(Dispatchers.IO) { Store.version(c, d) } }
    val due by produceState(false, d.id, g) { value = withContext(Dispatchers.IO) { Installer.due(c, d) } }
    var menu by remember { mutableStateOf(false) }; var name by remember { mutableStateOf(false) }; var gone by remember { mutableStateOf(false) }; val users = Fleet.users(d.id, l.devices)
    if (name) Ask(t("Name", "名前", "名称"), d.name, check = { if (it.isBlank() || it.length > 40) l.t("1 to 40 characters", "1〜40文字", "1～40个字符") else null }, close = { name = false }) { name = false; l.set(d.id, Settings.NAME, it) }
    if (gone) Sure(t("Delete “${d.name}”?", "「${d.name}」を削除しますか？", "要删除“${d.name}”吗？"), t("All its apps, data and keys are deleted. This cannot be undone.", "アプリ・データ・鍵がすべて消えます。元には戻せません。", "应用、数据和密钥都会被删除，无法恢复。"), t("Delete", "削除", "删除"), true, { gone = false }) { Installer.remove(c, d, l.say); back() }
    Page(d.name, back, listOfNotNull(d.conf[Fleet.MODEL].takeIf { it.isNotEmpty() && it != d.name }, ("HarmonyOS " + version).trim()).joinToString(" · "), actions = {
        IconButton({ menu = true }, shapes = IconButtonDefaults.shapes()) { Sign(R.drawable.ic_more_vert, t("More", "その他", "更多")) }
        DropdownMenu(menu, { menu = false }, shape = MaterialTheme.shapes.large) {
            DropdownMenuItem({ Text(t("Rename", "名前を変更", "重命名")) }, { menu = false; name = true }, leadingIcon = { Sign(R.drawable.ic_edit) })
            DropdownMenuItem({ Text(t("Duplicate", "複製", "复制")) }, { menu = false; go("new/${d.id}") }, leadingIcon = { Sign(R.drawable.ic_content_copy) })
            DropdownMenuItem({ Text(t("Delete", "削除", "删除")) }, { menu = false; gone = true }, leadingIcon = { Sign(R.drawable.ic_delete) }, enabled = users.isEmpty() && g == Stage.OFF) }
    }) { p -> Column(p) {
        Surface(Modifier.fillMaxWidth(), RoundedCornerShape(36.dp), if (g == Stage.OFF) MaterialTheme.colorScheme.surfaceBright else MaterialTheme.colorScheme.primaryContainer) { Column(Modifier.padding(24.dp), Arrangement.spacedBy(20.dp)) {
            val up = s?.took?.get(Stage.READY); Head(l.t(g.en, g.ja, g.zh), if (g == Stage.READY && up != null) t("Started in ${up / 1000} s", "${up / 1000}秒で起動", "启动用时${up / 1000}秒") else if (g == Stage.OFF) (if (d.base == null) t("Has its own system files", "専用のシステムを使用", "使用独立的系统文件") else t("Shares the system of ${l.device(d.base!!)?.name}", "「${l.device(d.base!!)?.name}」のシステムを共有", "共享“${l.device(d.base!!)?.name}”的系统")) else "${(g.part * 100).toInt()}%", { Shot(d, g != Stage.OFF) })
            AnimatedVisibility(g.busy) { Column(verticalArrangement = Arrangement.spacedBy(16.dp)) { StageBar(g); Steps(g, s) } }
            AnimatedVisibility(g == Stage.STOPPING) { StageBar(g) }
            PowerButtons(d, power, true) } }
        for (j in Installer.jobs.filter { it.device == d.id && !(it.big && it.done) }) key(j.number) { JobCard(j) { go("job/${j.number}") } }
        val m = s?.meter; val sim = d.conf["sim.0.type"]
        val way = remember { moe.n4tsu.ash.Store.app(c)[Settings.MENU] }; Group(note = if (way == "button") t("On HarmonyOS' screen, the round button opens the menu.", "HarmonyOSの画面では、丸いボタンを押すとメニューが出ます。", "在HarmonyOS画面中，点按圆形按钮可打开菜单。") else if (d.pc) t("On HarmonyOS' screen, swipe with three fingers from the left for the menu.", "HarmonyOSの画面では、左から3本指でスワイプするとメニューが出ます。", "在HarmonyOS画面中，用三指从左侧滑入可打开菜单。") else t("On HarmonyOS' screen, swipe with three fingers from the top for the menu (from the left when it lies on its side).", "HarmonyOSの画面では、上から3本指でスワイプするとメニューが出ます（横向きのときは左から）。", "在HarmonyOS画面中，用三指从顶部向下滑动可打开菜单（横屏时从左侧滑入）。")) {
            page(R.drawable.ic_speed, t("Performance", "パフォーマンス", "性能"), if (g == Stage.READY && m != null) "${m.fps.toInt()} FPS · CPU ${m.cpu.toInt()}%" else if (d.conf.on(Settings.OVERLAY)) t("Overlay on", "オーバーレイ表示中", "已显示悬浮窗") else t("Overlay off", "オーバーレイなし", "未显示悬浮窗")) { open("speed") }
            page(R.drawable.ic_wifi, t("Network", "ネットワーク", "网络"), if (d.conf[Settings.NET] == "auto" && sim.isEmpty()) t("As Android's", "Androidと同じ", "与Android相同") else listOfNotNull(modeName(d.conf[Settings.NET]).takeIf { d.conf[Settings.NET] != "auto" }, Link.kinds.firstOrNull { it.first == sim }?.second).joinToString(" · ")) { open("net") }
            page(R.drawable.ic_apps, t("Apps", "アプリ", "应用"), t("Install HAP", "HAPの導入", "安装HAP")) { open("apps") }
            page(R.drawable.ic_description, t("Logs", "ログ", "日志"), "hilog · kernel · init · runtime") { open("logs") }
            page(R.drawable.ic_terminal, t("Root shell", "rootシェル", "root Shell"), if (l.sessions[d.id] != null) t("Open", "接続中", "已连接") else t("Type commands", "コマンドで操作", "用命令操作")) { open("shell") }
            page(R.drawable.ic_folder, t("Files", "ファイル", "文件"), t("Look and edit", "システムとデータのファイルを確認・編集", "查看和编辑系统与数据文件")) { open("files") }
            page(R.drawable.ic_tune, t("System", "システム編集", "系统编辑"), d.conf["device.name"].ifEmpty { t("Identity, display, …", "機種情報・画面など", "设备信息、显示等") }) { open("system") }
            page(R.drawable.ic_info, t("About this container", "コンテナの情報", "容器信息"), if (due) t("Upgraded at the next start", "次回の起動時に更新されます", "下次启动时更新") else t("Origin, versions, upgrades", "作成日・バージョン・更新履歴", "创建时间、版本、更新记录")) { open("about") }
        }
        Storage(d)
    } }
}
/** The way to the first picture, step by step, with the time each was reached. */
@Composable private fun Steps(g: Stage, s: State?) { val l = LocalLive.current; val x = listOf(Stage.PREPARE, Stage.INIT, Stage.SERVICES, Stage.GRAPHICS, Stage.PICTURE, Stage.READY); StepList(x.map { l.t(it.en, it.ja, it.zh) }, x.indexOf(g)) { i -> s?.took?.get(x[i])?.takeIf { x[i] <= g }?.let { "${it / 1000}.${it % 1000 / 100} s" } } }

@Composable private fun Storage(d: Device) { val c = LocalContext.current; val l = LocalLive.current; var n by remember { mutableStateOf<Pair<Long, Long>?>(null) }; LaunchedEffect(d.id) { n = withContext(Dispatchers.IO) { val r = Store.folder(c, d.id); Installer.size(c, r) to Installer.size(c, java.io.File(r, "root/data")) } }
    Group(t("Storage", "ストレージ", "存储空间")) { info(R.drawable.ic_storage, t("In all", "合計", "合计"), n?.let { Meter.size(it.first) } ?: "…"); info(R.drawable.ic_apps, t("Apps and data", "アプリとデータ", "应用和数据"), n?.let { Meter.size(it.second) } ?: "…"); info(R.drawable.ic_save, t("Free in Android", "Androidの空き容量", "Android可用空间"), Meter.size(l.free)) } }

@Composable fun modeName(m: String) = when (m) { "wifi" -> "Wi-Fi"; "mobile" -> t("Mobile", "モバイル", "移动网络"); "cable" -> t("Cable", "有線", "有线"); "off" -> t("Offline", "圏外", "无服务"); else -> t("As Android", "Androidと同じ", "与Android相同") }

// ---- performance ----
@Composable fun SpeedPage(d: Device, back: () -> Unit) { val l = LocalLive.current; val past = l.past[d.id] ?: emptyList(); val m = past.lastOrNull(); val on = l.on(d.id)
    Page(t("Performance", "パフォーマンス", "性能"), back, d.name) { p -> Column(p) {
        Group(note = t("Drag it with a finger; a tap makes it small or large.", "指で動かせます。タップで大小が切り替わります。", "可以用手指拖动，点按可切换大小。")) { switch(R.drawable.ic_speed, t("Overlay on HarmonyOS", "HarmonyOSの画面に重ねて表示", "在HarmonyOS画面上显示悬浮窗"), t("FPS, CPU, memory, temperature, power, network", "FPS・CPU・メモリ・温度・電力・通信量", "帧率、CPU、内存、温度、功耗、流量"), d.conf.on(Settings.OVERLAY)) { l.set(d.id, Settings.OVERLAY, if (it) "1" else "0") } }
        if (!on || m == null) Nothing(R.drawable.ic_speed, t("Nothing to measure", "計測データがありません", "没有测量数据"), t("The curves appear while HarmonyOS runs.", "HarmonyOSの動作中にグラフが出ます。", "HarmonyOS运行时会显示曲线。"))
        else { val s = MaterialTheme.colorScheme
            Curve(t("Frame rate", "フレームレート", "帧率"), "${m.fps.toInt()} FPS", past.map { it.fps }, 60f, s.primary); Curve("CPU", "${m.cpu.toInt()}%", past.map { it.cpu }, 100f, s.primary); Curve(t("Memory", "メモリ", "内存"), Meter.size(m.memory), past.map { it.memory / 1048576f }, 1024f, s.primary); Curve(t("Network", "通信", "流量"), "↓${Meter.size(m.down)}/s ↑${Meter.size(m.up)}/s", past.map { (it.down + it.up) / 1024f }, 100f, s.primary)
            Group { if (m.chip > 0) info(R.drawable.ic_thermostat, t("SoC temperature", "SoCの温度", "SoC温度"), "${m.chip.toInt()} ℃"); info(R.drawable.ic_thermostat, t("Battery temperature", "電池の温度", "电池温度"), "${"%.1f".format(m.heat)} ℃"); info(R.drawable.ic_bolt, t("Power, Android included", "消費電力（Androidを含む全体）", "功耗（包括Android在内的整机）"), if (m.fed) t("Not measurable while plugged in", "給電中は計測できません", "充电时无法测量") else if (m.watts > 0) "${"%.1f".format(m.watts)} W" else "…"); info(R.drawable.ic_memory, t("Memory left for Android", "Androidの空きメモリ", "Android可用内存"), Meter.size(m.free)); info(R.drawable.ic_apps, t("Programs", "プロセス数", "进程数"), "${m.programs}") } }
    } } }
@Composable private fun Curve(title: String, now: String, v: List<Float>, least: Float, colour: Color) = Surface(Modifier.fillMaxWidth(), RoundedCornerShape(28.dp), MaterialTheme.colorScheme.surfaceBright) { Column(Modifier.padding(20.dp)) {
    Row(verticalAlignment = Alignment.Bottom) { Text(title, Modifier.weight(1f), style = MaterialTheme.typography.titleSmall, color = MaterialTheme.colorScheme.onSurfaceVariant); Text(now, style = MaterialTheme.typography.headlineSmallEmphasized) }
    val grid = MaterialTheme.colorScheme.outlineVariant; Canvas(Modifier.padding(top = 12.dp).fillMaxWidth().height(72.dp)) { val most = maxOf(least, (v.maxOrNull() ?: 0f) * 1.1f); val n = 89; for (k in 0..2) drawLine(grid, Offset(0f, size.height * k / 2), Offset(size.width, size.height * k / 2), 1f); if (v.size > 1) { val line = Path(); v.forEachIndexed { i, x -> val px = size.width * (n - (v.size - 1 - i)) / n; val py = size.height * (1 - x / most); if (i == 0) line.moveTo(px, py) else line.lineTo(px, py) }
        val area = Path().apply { addPath(line); lineTo(size.width, size.height); lineTo(size.width * (n - v.size + 1) / n, size.height); close() }; drawPath(area, colour.copy(alpha = .16f)); drawPath(line, colour, style = Stroke(3.dp.toPx(), cap = StrokeCap.Round, join = StrokeJoin.Round)) } } } }
