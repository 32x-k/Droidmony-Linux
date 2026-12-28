package moe.n4tsu.ash.ui

import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.*
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import moe.n4tsu.ash.*
import moe.n4tsu.ash.R
import droidmony.*
import kotlinx.coroutines.*

/** The second tab: what belongs to Droidmony and not to one container. */
@Composable fun SettingsPage(open: (String) -> Unit) { val c = LocalContext.current; val l = LocalLive.current; var s by remember { mutableStateOf(Store.app(c)) }; val home = androidx.activity.compose.LocalActivity.current as? Home; val g = rememberLeave(); val v = remember { c.packageManager.getPackageInfo(c.packageName, 0).versionName ?: "" }
    val sizes by produceState(emptyMap<String, Long>(), l.devices.map { it.id }) { val m = LinkedHashMap<String, Long>(); for (d in l.devices) { m[d.id] = withContext(Dispatchers.IO) { Installer.size(c, Store.folder(c, d.id)) }; value = LinkedHashMap(m) } }
    val own = remember { Limits.maker(c) }; val yes = allowed(true); val no = allowed(false)
    Page(t("Settings", "設定", "设置"), null, large = true) { p -> Column(p) {
        Surface(Modifier.fillMaxWidth(), RoundedCornerShape(36.dp), MaterialTheme.colorScheme.primaryContainer) { Box(Modifier.padding(24.dp)) { Head("Droidmony", t("Version $v", "バージョン $v", "版本 $v"), { Logo(64.dp) }) } }
        Group(t("Start", "起動", "启动")) { switch(R.drawable.ic_play_arrow, t("Start the last container with the app", "アプリを開いたら前回のコンテナを起動", "打开应用时启动上次的容器"), null, s.on(Settings.AUTOSTART)) { Store.app(c, Settings.AUTOSTART, if (it) "1" else "0"); s = Store.app(c) } }
        Group(t("Menu over HarmonyOS", "HarmonyOSの画面で開くメニュー", "HarmonyOS画面中的菜单"), t("If three fingers already do something else in Android, choose the button. It can be dragged anywhere on the screen.", "Androidの3本指スクリーンショットなどと干渉する場合は、ボタンを選んでください。ボタンは指で好きな場所に動かせます。", "如果与Android的三指截屏等操作冲突，请选择按钮。按钮可以拖动到任意位置。")) {
            choice(R.drawable.ic_menu, t("Open it with", "メニューの開き方", "打开方式"), listOf("swipe" to l.t("3 fingers", "3本指", "三指"), "button" to l.t("Button", "ボタン", "按钮"), "both" to l.t("Both", "両方", "两者")), s[Settings.MENU]) { Store.app(c, Settings.MENU, it); s = Store.app(c) } }
        Group(t("Storage", "ストレージ", "存储空间")) { for (d in l.devices) info(if (d.pc) R.drawable.ic_laptop_mac else R.drawable.ic_phone_android, d.name, sizes[d.id]?.let { Meter.size(it) } ?: "…"); info(R.drawable.ic_storage, l.t("Free in Android", "Androidの空き容量", "Android可用空间"), Meter.size(l.free)) }
        Group(t("Android's permissions", "Androidの権限", "Android权限"), t("Location is only for the name of the Wi-Fi network: Android tells it to no app without.", "位置情報は、Wi-Fiの名前を知るためだけに使います。Androidの決まりで、これがないと名前を取得できません。", "位置权限仅用于获取Wi-Fi名称。按照Android的规定，没有此权限就无法获取。")) {
            tap(R.drawable.ic_battery_full, l.t("Battery limit", "電池の制限", "电池限制"), if (g.battery) l.t("No limit", "制限なし", "无限制") else l.t("Limited: HarmonyOS can stop with the screen off", "制限あり。画面を消すとHarmonyOSが止まることがあります", "有限制。关闭屏幕后，HarmonyOS可能会停止")) { Limits.openBattery(c) }
            if (own != null) maker(l) { Limits.openMaker(c) }
            tap(R.drawable.ic_account_tree, l.t("Limit on processes", "プロセス数の制限", "进程数限制"), if (g.processes) l.t("No limit", "制限なし", "无限制") else l.t("Limited: HarmonyOS can end halfway", "制限あり。HarmonyOSが途中で終了することがあります", "有限制。HarmonyOS可能会中途退出")) { open("processes") }
            tap(R.drawable.ic_notifications, l.t("Notifications", "通知", "通知"), if (g.note) yes else no) { if (g.note) Limits.details(c) else askNotes(home) }; tap(R.drawable.ic_camera, l.t("Camera and microphone", "カメラとマイク", "相机和麦克风"), if (g.media) yes else no) { if (g.media) Limits.details(c) else askMedia(home) }
            tap(R.drawable.ic_wifi, l.t("Name of the Wi-Fi", "Wi-Fiの名前", "Wi-Fi名称"), if (g.wifi) yes else no) { if (g.wifi) Limits.details(c) else askWifi(home) }; tap(R.drawable.ic_settings, l.t("All in Android's settings", "Androidの設定で見る", "在Android设置中查看")) { Limits.details(c) } }
        Group(t("About Droidmony", "Droidmonyについて", "关于Droidmony"), t("Runs HarmonyOS' own programs as ordinary processes of an Android app: no virtual machine, no root. The firmware is HUAWEI's and not part of the app. Not made or endorsed by HUAWEI.", "HarmonyOS本来のプログラムを、Androidアプリの普通のプロセスとして動かします。仮想マシンもAndroidのroot化も使いません。ファームウェアはHUAWEIのもので、アプリには含まれません。HUAWEIが作成・承認したアプリではありません。", "Droidmony将HarmonyOS原本的程序作为Android应用的普通进程运行，不使用虚拟机，也不需要在Android上获取root权限。固件属于HUAWEI，不包含在应用中。本应用并非由HUAWEI开发或认可。")) {
            tap(R.drawable.ic_license, l.t("Licenses", "ライセンス", "许可证"), "AGPL-3.0") { open("licenses") }
            tap(R.drawable.ic_restart_alt, l.t("Go through the setup again", "初回セットアップをもう一度", "重新进行初次设置")) { open("setup") } }
    } } }
