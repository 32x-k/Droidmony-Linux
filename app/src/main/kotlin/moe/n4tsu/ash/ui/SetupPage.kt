package moe.n4tsu.ash.ui

import android.Manifest
import android.content.*
import android.os.Build
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.*
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.*
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.*
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.unit.*
import moe.n4tsu.ash.*
import moe.n4tsu.ash.R
import droidmony.*
import kotlinx.coroutines.*

/** How the phone stands to Droidmony; looked up anew all the time, because the user changes it in Android's settings and comes back. */
data class Leave(val battery: Boolean, val processes: Boolean, val developer: Boolean, val switch: String?, val note: Boolean, val media: Boolean, val wifi: Boolean)
private fun leave(c: Context): Leave { fun has(p: String) = c.checkSelfPermission(p) == android.content.pm.PackageManager.PERMISSION_GRANTED
    return Leave(Limits.battery(c), Limits.processes(c), Limits.developer(c), Limits.switchName(c), if (Build.VERSION.SDK_INT >= 33) has(Manifest.permission.POST_NOTIFICATIONS) else c.getSystemService(android.app.NotificationManager::class.java).areNotificationsEnabled(), has(Manifest.permission.CAMERA) && has(Manifest.permission.RECORD_AUDIO), has(Manifest.permission.ACCESS_FINE_LOCATION)) }
@Composable fun rememberLeave(): Leave { val c = LocalContext.current; var v by remember { mutableStateOf(leave(c)) }; LaunchedEffect(Unit) { while (true) { delay(700); v = leave(c) } }; return v }

fun askNotes(h: Home?) = if (Build.VERSION.SDK_INT >= 33) h?.ask(Manifest.permission.POST_NOTIFICATIONS) else h?.let { Limits.details(it) }
fun askMedia(h: Home?) = h?.ask(Manifest.permission.CAMERA, Manifest.permission.RECORD_AUDIO)
fun askWifi(h: Home?) = h?.ask(Manifest.permission.ACCESS_FINE_LOCATION, Manifest.permission.ACCESS_COARSE_LOCATION)
@Composable fun allowed(on: Boolean) = if (on) t("Allowed", "許可済み", "已允许") else t("Not allowed", "許可されていません", "未允许")
@Composable private fun Mark(on: Boolean) = if (on) Sign(R.drawable.ic_check_circle, null, tint = MaterialTheme.colorScheme.primary) else Sign(R.drawable.ic_expand_more, null, Modifier.turned(), MaterialTheme.colorScheme.onSurfaceVariant)

/** Droidmony's own setup, before the first container: what the phone is, the two limits that would stop HarmonyOS, and what it may use. `first`: nobody has been through it yet. */
@Composable fun SetupPage(first: Boolean, close: () -> Unit, create: (() -> Unit)?) {
    val c = LocalContext.current; val l = LocalLive.current; val home = androidx.activity.compose.LocalActivity.current as? Home; val v = rememberLeave()
    val steps = listOf("hello", "phone", "battery", "processes", "allow", "swipe", "done"); var step by rememberSaveable { mutableIntStateOf(0) }; var tried by rememberSaveable { mutableStateOf(false) }; val at = steps[step]; var way by remember { mutableStateOf(Store.app(c)[Settings.MENU]) }; val practice = rememberPractice(at == "swipe", way) { tried = true }; val on = { if (step < steps.lastIndex) step++ }; BackHandler(step > 0) { step-- }
    val todo = at == "battery" && !v.battery || at == "processes" && !v.processes || at == "swipe" && !tried
    Box(Modifier.fillMaxSize()) { Steps(step - 1, steps.size - 1, if (first) null else close, if (step > 0) ({ step-- }) else null, if (todo) on else null, { h -> when {
        at == "hello" -> Onward(t("Begin", "はじめる", "开始"), h) { on() }
        at == "battery" && todo -> Onward(t("Lift the limit", "制限を外す", "解除限制"), h, R.drawable.ic_battery_full) { Limits.openBattery(c) }
        at == "processes" && todo -> ProcessButton(v, h)
        at == "swipe" -> Onward(t("Next", "次へ", "下一步"), h, enabled = tried) { on() }
        at == "done" -> if (create != null) Onward(t("Create a container", "コンテナを作成", "创建容器"), h, R.drawable.ic_add) { create() } else Onward(t("Done", "完了", "完成"), h) { close() }
        else -> Onward(t("Next", "次へ", "下一步"), h) { on() } } }) { i -> when (steps[i + 1]) {
        "hello" -> Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(24.dp), Arrangement.spacedBy(32.dp, Alignment.CenterVertically), Alignment.CenterHorizontally) {
            Logo(176.dp)
            Text(t("Welcome to Droidmony", "Droidmonyへようこそ", "欢迎使用Droidmony"), style = MaterialTheme.typography.headlineLargeEmphasized, textAlign = androidx.compose.ui.text.style.TextAlign.Center) }
        "phone" -> { val room = Firmware.room("phone").first; val much = l.free == 0L || l.free > room; Question(R.drawable.ic_phone_android, t("Requirements", "動作要件", "运行要求"), t("What it takes to run HarmonyOS.", "HarmonyOSを動かすために必要な条件です。", "运行HarmonyOS需要满足以下条件。")) {
            Group { line(R.drawable.ic_memory, l.t("Chip", "チップ", "芯片"), listOf(Build.SOC_MANUFACTURER.replace("QTI", "Qualcomm"), Build.SOC_MODEL).filter { it != Build.UNKNOWN }.joinToString(" ").ifEmpty { "—" } + l.t(" · needs Snapdragon", "（必要: Snapdragon）", "（需要：Snapdragon）")) { State(Limits.snapdragon) }; line(R.drawable.ic_settings, "Android", Build.VERSION.RELEASE + l.t(" · needs 12 or newer", "（必要: 12以上）", "（需要：12或更高版本）")) { State(true) }; line(R.drawable.ic_terminal, l.t("Kernel", "カーネル", "内核"), Limits.kernel.substringBefore('-') + l.t(" · needs 4.19 or newer", "（必要: 4.19以上）", "（需要：4.19或更高版本）")) { State(Limits.kernelGood) }; line(R.drawable.ic_storage, l.t("Free space", "空き容量", "可用空间"), Meter.size(l.free) + l.t(" · needs ${Meter.size(room)}", "（必要: ${Meter.size(room)}以上）", "（需要：至少${Meter.size(room)}）")) { State(much) } }
            if (!Limits.snapdragon) Notice(R.drawable.ic_error, t("Only Snapdragon phones are supported for now. HarmonyOS cannot draw its screen on other chips.", "現状ではSnapdragon搭載スマホのみ対応しています。ほかのチップではHarmonyOSの画面を表示できません。", "目前仅支持搭载Snapdragon芯片的手机。其他芯片无法显示HarmonyOS的画面。"), true)
            if (!Limits.kernelGood) Notice(R.drawable.ic_error, t("Linux 4.19 or newer is needed.", "カーネル4.19以上が必要です。", "需要4.19或更高版本的内核。"), true)
            if (!much) Notice(R.drawable.ic_warning, t("Creating a container takes ${Meter.size(room)}. Make some space first.", "コンテナの作成には${Meter.size(room)}の空きが必要です。先に空きを増やしてください。", "创建容器需要${Meter.size(room)}可用空间。请先释放空间。"), true) } }
        "battery" -> Question(R.drawable.ic_battery_full, t("Lift the battery limit", "電池の制限を外す", "解除电池限制"), t("Android stops apps to save power. HarmonyOS then ends with the screen off or while you use another app.", "Androidは節電のためにアプリを止めます。制限があると、画面を消したときや別のアプリを使っているときに、HarmonyOSも止まります。", "Android会为了省电而停止应用。如果有限制，关闭屏幕或使用其他应用时，HarmonyOS也会停止。")) {
            Standing(v.battery, t("No limit", "制限なし", "无限制"), t("Limited", "制限されています", "受限制"), if (v.battery) t("Android leaves Droidmony running.", "電池の制限でHarmonyOSが止まることはありません。", "HarmonyOS不会因电池限制而停止。") else t("Tap “Lift the limit” and answer “Allow”.", "「制限を外す」を押して、「許可」を選びます。", "点按“解除限制”，然后选择“允许”。"))
            if (remember { Limits.maker(c) } != null) Group(if (Limits.samsung) t("Samsung's own setting", "Samsung独自の設定", "三星特有的设置") else t("Xiaomi's own setting", "Xiaomi独自の設定", "小米特有的设置")) { maker(l) { Limits.openMaker(c) } } }
        "processes" -> Question(R.drawable.ic_account_tree, t("Lift the limit on processes", "プロセス数の制限を外す", "解除进程数限制"), t("Android allows 32 child processes for all apps together. HarmonyOS needs more than 100, and is ended when they are too many.", "Androidは、アプリの子プロセスを全体で32個までに制限しています。HarmonyOSは100個以上使うため、制限があると途中で終了します。", "Android将所有应用的子进程总数限制为32个。HarmonyOS需要100个以上，因此有限制时会中途退出。")) { ProcessSteps(v) }
        "allow" -> Question(R.drawable.ic_notifications, t("What Droidmony may use", "Droidmonyに許可する権限", "授予Droidmony的权限"), t("All of it can be left out, and changed later in the settings.", "許可しなくてもHarmonyOSは起動します。あとからDroidmonyの設定で変えられます。", "不授予这些权限，HarmonyOS也能启动。之后可以在Droidmony的设置中更改。")) { Group {
            tap(R.drawable.ic_notifications, l.t("Notifications", "通知", "通知"), l.t("Progress of a download, and a running container", "ダウンロードの進み具合と、動作中のコンテナを表示します", "显示下载进度和正在运行的容器"), end = { Mark(v.note) }) { askNotes(home) }
            tap(R.drawable.ic_camera, l.t("Camera and microphone", "カメラとマイク", "相机和麦克风"), l.t("For the apps inside HarmonyOS", "HarmonyOSのアプリで撮影や録音に使います", "供HarmonyOS中的应用拍摄和录音"), end = { Mark(v.media) }) { askMedia(home) }
            tap(R.drawable.ic_wifi, l.t("Location", "位置情報", "位置信息"), l.t("Only for the name of the Wi-Fi, which Android tells no app without", "Wi-Fiの名前を知るためだけに使います", "仅用于获取Wi-Fi名称"), end = { Mark(v.wifi) }) { askWifi(home) } } }
        "swipe" -> PracticePage(practice, tried, way) { Store.app(c, Settings.MENU, it); way = it; tried = false }
        else -> { val all = v.battery && v.processes; Question(if (all) R.drawable.ic_check_circle else R.drawable.ic_warning, if (all) t("All is ready", "準備ができました", "准备就绪") else t("A limit is still on", "制限が残っています", "仍有限制未解除"), if (all) t("Next comes a container: one HarmonyOS of its own.", "HarmonyOSを入れるコンテナを作りましょう。", "接下来创建一个用于安装HarmonyOS的容器吧。") else t("Android can stop HarmonyOS while a limit is on. Tap a limit to lift it.", "制限があると、HarmonyOSが途中で止まることがあります。項目を押すと、制限を外す画面に戻ります。", "有限制时，HarmonyOS可能会中途停止。点按相应项目，可返回解除限制的页面。")) { Group {
            tap(R.drawable.ic_battery_full, l.t("Battery limit", "電池の制限", "电池限制"), if (v.battery) l.t("No limit", "制限なし", "无限制") else l.t("Limited", "制限されています", "受限制"), end = { State(v.battery) }) { step = steps.indexOf("battery") }
            tap(R.drawable.ic_account_tree, l.t("Limit on processes", "プロセス数の制限", "进程数限制"), if (v.processes) l.t("No limit", "制限なし", "无限制") else l.t("Limited", "制限されています", "受限制"), end = { State(v.processes) }) { step = steps.indexOf("processes") } }
            if (create != null) TextButton(close, modifier = Modifier.align(Alignment.CenterHorizontally), shapes = ButtonDefaults.shapes()) { Text(t("Create one later", "あとで作成する", "稍后创建")) } } }
    } }; practice?.let { PracticeMenu(it) } }
}
@Composable private fun State(good: Boolean) = Sign(if (good) R.drawable.ic_check_circle else R.drawable.ic_warning, null, tint = if (good) MaterialTheme.colorScheme.primary else MaterialTheme.colorScheme.error)
private fun Rows.line(icon: Int, title: String, below: String, end: (@Composable () -> Unit)? = null) = row { s -> SegmentedListItem(s, colors = ListItemDefaults.segmentedColors(containerColor = MaterialTheme.colorScheme.surfaceBright), leadingContent = { Sign(icon, tint = MaterialTheme.colorScheme.onSurfaceVariant) }, supportingContent = { Text(below) }, trailingContent = end) { Text(title) } }
/** How one of the limits stands, large. */
@Composable fun Standing(good: Boolean, yes: String, no: String, below: String, icon: Int = R.drawable.ic_lock) = Surface(Modifier.fillMaxWidth(), RoundedCornerShape(36.dp), if (good) MaterialTheme.colorScheme.primaryContainer else MaterialTheme.colorScheme.surfaceBright) { Box(Modifier.padding(24.dp)) { Head(if (good) yes else no, below, { Art(if (good) R.drawable.ic_check_circle else icon, 56.dp, good) }) } }

fun Rows.maker(l: Live, go: () -> Unit) = if (Limits.samsung) tap(R.drawable.ic_bolt, l.t("Never auto sleeping apps", "自動でスリープしないアプリ", "从不自动休眠的应用"), l.t("Add Droidmony to the list", "一覧にDroidmonyを追加します", "将Droidmony添加到列表"), onClick = go) else tap(R.drawable.ic_bolt, l.t("Background autostart", "バックグラウンドでの自動起動", "后台自启动"), l.t("Switch it on for Droidmony", "一覧のDroidmonyをオンにします", "在列表中打开Droidmony"), onClick = go)

/** What the switch is called: as this phone writes it. */
@Composable private fun name(v: Leave) = v.switch ?: t("Disable child process restrictions", "子プロセスの制限を無効にする", "停用子进程限制")
/** The way to the switch, as many steps as this phone needs. */
@Composable private fun ProcessSteps(v: Leave) { val c = LocalContext.current; val l = LocalLive.current; val n = name(v)
    Standing(v.processes, t("No limit", "制限なし", "无限制"), t("Limited", "制限されています", "受限制"), if (v.processes) t("HarmonyOS can start all its processes.", "HarmonyOSのプロセスをすべて動かせます。", "HarmonyOS可以启动所需的全部进程。") else if (v.switch == null) t("Android's settings have no switch for it here. It takes a computer with adb.", "Androidの設定アプリに切り替えるスイッチがないため、パソコンのadbで変更します。", "Android设置中没有相应的开关，需要在电脑上用adb更改。") else t("Two steps in Android's settings.", "Androidの設定で、次の2つを行います。", "在Android设置中完成以下两步。"))
    if (v.processes) return
    if (v.switch != null) Group { val build = if (Limits.samsung) l.t("In “Software information”, tap “Build number” seven times", "「ソフトウェア情報」の「ビルド番号」を7回押します", "在“软件信息”中，连续点按“编译编号”7次") else if (Limits.xiaomi) l.t("Tap “OS version” seven times", "「OSバージョン」を7回押します", "连续点按“OS版本”7次") else l.t("Tap “Build number” seven times", "「ビルド番号」を7回押します", "连续点按“版本号”7次")
        tap(null, l.t("1. Developer options", "1. 開発者向けオプションを出す", "1. 显示开发者选项"), if (v.developer) l.t("On", "有効になっています", "已启用") else build, end = { Mark(v.developer) }) { if (v.developer) Limits.openDeveloper(c) else Limits.openAbout(c) }
        tap(null, l.t("2. The switch", "2. スイッチをオンにする", "2. 打开开关"), l.t("“$n”", "「$n」", "“$n”"), enabled = v.developer, end = { Mark(false) }) { Limits.openDeveloper(c) } }
    Group(if (v.switch == null) null else t("If the switch is not there", "スイッチが見つからないとき", "找不到开关时"), t("Developer options stay on: switched off, Android sets the limit again. A limit lifted with device_config alone is not shown here.", "開発者向けオプションはオンのままにしてください。オフにすると制限が元に戻ります。adbのdevice_configだけで変更した場合は、制限を外しても「制限されています」と表示されます。", "请保持开发者选项开启。关闭后，限制会恢复。如果只用adb的device_config更改，即使限制已解除，这里仍会显示“受限制”。")) {
        row { s -> SegmentedListItem({ copy(c) }, s, colors = ListItemDefaults.segmentedColors(containerColor = MaterialTheme.colorScheme.surfaceBright), leadingContent = { Sign(R.drawable.ic_terminal) }, supportingContent = { Text(Limits.ADB, fontFamily = FontFamily.Monospace, style = MaterialTheme.typography.bodySmall) }, trailingContent = { Sign(R.drawable.ic_content_copy, l.t("Copy", "コピー", "复制")) }) { Text(l.t("With adb, from a computer", "パソコンからadbで変更", "在电脑上用adb更改")) } } } }
private fun copy(c: Context) = c.getSystemService(ClipboardManager::class.java).setPrimaryClip(ClipData.newPlainText("adb", Limits.ADB))
@Composable private fun RowScope.ProcessButton(v: Leave, h: Dp) { val c = LocalContext.current
    if (v.switch == null) Onward(t("Copy the command", "コマンドをコピー", "复制命令"), h, R.drawable.ic_content_copy) { copy(c) } else if (v.developer) Onward(t("Open developer options", "開発者向けオプションを開く", "打开开发者选项"), h, R.drawable.ic_open_in_new) { Limits.openDeveloper(c) } else Onward(t("Open “About phone”", "端末情報を開く", "打开“关于手机”"), h, R.drawable.ic_open_in_new) { Limits.openAbout(c) } }

/** The same step by itself, from the settings. */
@Composable fun ProcessPage(back: () -> Unit) { val v = rememberLeave(); val h = ButtonDefaults.MediumContainerHeight
    Page(t("Limit on processes", "プロセス数の制限", "进程数限制"), back, bottom = { if (!v.processes) Box(Modifier.fillMaxWidth().navigationBarsPadding(), Alignment.Center) { Row(Modifier.widthIn(max = 560.dp).fillMaxWidth().padding(20.dp, 12.dp)) { ProcessButton(v, h) } } }) { p -> Column(p) {
        Text(t("Android allows 32 child processes for all apps together. HarmonyOS needs more than 100, and is ended when they are too many.", "Androidは、アプリの子プロセスを全体で32個までに制限しています。HarmonyOSは100個以上使うため、制限があると途中で終了します。", "Android将所有应用的子进程总数限制为32个。HarmonyOS需要100个以上，因此有限制时会中途退出。"), Modifier.padding(horizontal = 8.dp), MaterialTheme.colorScheme.onSurfaceVariant, style = MaterialTheme.typography.bodyMedium); ProcessSteps(v) } } }
