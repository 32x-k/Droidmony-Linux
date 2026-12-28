package moe.n4tsu.ash

import android.content.res.Configuration
import android.os.Bundle
import androidx.activity.*
import androidx.activity.compose.*
import androidx.compose.animation.*
import androidx.compose.animation.core.*
import androidx.compose.foundation.*
import androidx.compose.foundation.gestures.*
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.*
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.*
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.unit.dp
import androidx.core.view.*
import moe.n4tsu.ash.ui.*
import droidmony.*
import kotlinx.coroutines.*

/** What three fingers bring over HarmonyOS' screen: from above when it stands upright, from the left when it lies on its side. HarmonyOS goes on behind it. */
class Menu : ComponentActivity() {
    override fun onCreate(saved: Bundle?) {
        super.onCreate(saved); enableEdgeToEdge(); WindowCompat.getInsetsController(window, window.decorView).apply { hide(WindowInsetsCompat.Type.systemBars()); systemBarsBehavior = WindowInsetsControllerCompat.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE }
        val live = Home.live(this); val id = intent.getStringExtra("device") ?: return finish()
        setContent { Theme { CompositionLocalProvider(LocalLive provides live) { LaunchedEffect(Unit) { live.watch() }; live.device(id)?.let { Sheet(it) } } } }
    }
    private fun leave() { finish(); @Suppress("DEPRECATION") overridePendingTransition(0, 0) }

    @Composable private fun Sheet(d: Device) {
        val l = LocalLive.current; val wide = LocalConfiguration.current.orientation == Configuration.ORIENTATION_LANDSCAPE; val m = MaterialTheme.motionScheme; val show = remember { MutableTransitionState(false).apply { targetState = true } }; var after by remember { mutableStateOf<(() -> Unit)?>(null) }
        val close = { then: (() -> Unit)? -> after = then; show.targetState = false }; LaunchedEffect(show.isIdle, show.currentState) { if (show.isIdle && !show.currentState) { leave(); after?.invoke() } }
        BackHandler { close(null) }; val dim by animateFloatAsState(if (show.targetState) .32f else 0f, m.defaultEffectsSpec(), label = "dim")
        Box(Modifier.fillMaxSize().background(Color.Black.copy(alpha = dim)).clickable(remember { MutableInteractionSource() }, null) { close(null) }) {
            AnimatedVisibility(show, Modifier.align(if (wide) Alignment.CenterStart else Alignment.TopCenter), enter = if (wide) slideInHorizontally(m.defaultSpatialSpec()) { -it } else slideInVertically(m.defaultSpatialSpec()) { -it }, exit = if (wide) slideOutHorizontally(m.fastEffectsSpec()) { -it } else slideOutVertically(m.fastEffectsSpec()) { -it }) {
                // back the way it came
                var pulled by remember { mutableFloatStateOf(0f) }; val drag = Modifier.draggable(rememberDraggableState { pulled += it }, if (wide) Orientation.Horizontal else Orientation.Vertical, onDragStarted = { pulled = 0f }, onDragStopped = { v -> if (pulled < -120 || v < -900) close(null) })
                Surface((if (wide) Modifier.fillMaxHeight().width(400.dp) else Modifier.fillMaxWidth().widthIn(max = 560.dp)).then(drag).clickable(remember { MutableInteractionSource() }, null) { }, if (wide) RoundedCornerShape(topEnd = 36.dp, bottomEnd = 36.dp) else RoundedCornerShape(bottomStart = 36.dp, bottomEnd = 36.dp), MaterialTheme.colorScheme.surfaceContainer) {
                    Column(Modifier.verticalScroll(rememberScrollState()).windowInsetsPadding(WindowInsets.displayCutout).padding(20.dp), Arrangement.spacedBy(20.dp)) { Contents(d, l, close)
                        if (!wide) Box(Modifier.align(Alignment.CenterHorizontally).size(36.dp, 4.dp).background(MaterialTheme.colorScheme.outlineVariant, CircleShape)) } } } }
    }

    @Composable private fun ColumnScope.Contents(d: Device, l: Live, close: ((() -> Unit)?) -> Unit) {
        val x = l.states[d.id]?.meter; val g = l.stage(d.id)
        Head(d.name, if (g == Stage.READY && x != null) "${x.fps.toInt()} FPS · CPU ${x.cpu.toInt()}% · ${Meter.size(x.memory)}" else l.t(g.en, g.ja, g.zh), { Face(d.pc, true) }) { FilledTonalIconButton({ close(null) }, shapes = IconButtonDefaults.shapes()) { Sign(R.drawable.ic_close, t("Close", "閉じる", "关闭")) } }
        Row(Modifier.fillMaxWidth(), Arrangement.SpaceBetween) {
            Quick(R.drawable.ic_arrow_back, t("Back", "戻る", "返回")) { close { l.key(d.id, 158) } }; Quick(R.drawable.ic_lock, t("Lock", "ロック", "锁屏")) { close { l.key(d.id, 116) } }
            Quick(R.drawable.ic_keyboard, t("Keyboard", "キーボード", "键盘")) { close { l.keys(d.id) } }
            Quick(R.drawable.ic_speed, t("Meter", "計測", "性能"), d.conf.on(Settings.OVERLAY)) { l.set(d.id, Settings.OVERLAY, if (d.conf.on(Settings.OVERLAY)) "0" else "1") }; Quick(R.drawable.ic_visibility, t("Stay on", "常時点灯", "常亮"), d.conf.on(Settings.AWAKE)) { l.set(d.id, Settings.AWAKE, if (d.conf.on(Settings.AWAKE)) "0" else "1") } }
        Group { choice(R.drawable.ic_wifi, l.t("Network", "HarmonyOSでのネットワーク表示", "HarmonyOS中显示的网络"), listOf("auto" to l.t("Auto", "自動", "自动"), "wifi" to "Wi-Fi", "mobile" to l.t("Mobile", "モバイル", "移动网络"), "off" to l.t("Off", "圏外", "无服务")), d.conf[Settings.NET]) { l.set(d.id, Settings.NET, it) } }
        Group { page(R.drawable.ic_terminal, l.t("Root shell", "rootシェル", "root Shell"), l.t("Type commands", "コマンドで操作", "用命令操作")) { close { l.page("device/${d.id}/shell") } }; page(R.drawable.ic_description, l.t("Logs", "ログ", "日志"), "hilog · kernel · init · runtime") { close { l.page("device/${d.id}/logs") } }; page(R.drawable.ic_tune, l.t("All about this container", "コンテナの詳細", "容器详情"), l.t("Apps, files, system", "アプリ・ファイル・システム編集", "应用、文件、系统编辑")) { close { l.page("device/${d.id}") } } }
        val h = ButtonDefaults.MediumContainerHeight; var sure by remember { mutableStateOf(false) }; if (sure) Sure(t("Switch HarmonyOS off?", "HarmonyOSを終了しますか？", "要关闭HarmonyOS吗？"), t("It is shut down in order.", "正規の手順で終了します。", "将按正常流程关机。"), t("Switch off", "終了", "关闭"), close = { sure = false }) { close { l.stop(d.id) } }
        Button({ sure = true }, shapes = ButtonDefaults.shapesFor(h), modifier = Modifier.fillMaxWidth().heightIn(h), contentPadding = ButtonDefaults.contentPaddingFor(h)) { Sign(R.drawable.ic_power_settings_new); Spacer(Modifier.width(8.dp)); Text(t("Switch off", "終了", "关闭")) }
    }
}
