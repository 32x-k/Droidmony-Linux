package moe.n4tsu.ash.ui

import androidx.compose.foundation.layout.*
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.*
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import moe.n4tsu.ash.*
import moe.n4tsu.ash.R
import droidmony.*
import kotlinx.coroutines.*
import java.text.DateFormat
import java.util.Date

/** Where a container comes from and what was done to it: its record (shared/.../Upgrade.kt). */
@Composable fun AboutPage(d: Device, back: () -> Unit) { val l = LocalLive.current; val c = LocalContext.current; val g = l.stage(d.id)
    val r by produceState<Settings?>(null, d.id, g) { value = withContext(Dispatchers.IO) { Record.read(Store.folder(c, d.id)) } }; val due by produceState(false, d.id, g) { value = withContext(Dispatchers.IO) { Installer.due(c, d) } }; val version by produceState("", d.id) { value = withContext(Dispatchers.IO) { Store.version(c, d) } }
    val unknown = t("Not recorded", "記録なし", "没有记录"); fun day(x: String) = x.toLongOrNull()?.let { DateFormat.getDateTimeInstance(DateFormat.MEDIUM, DateFormat.SHORT).format(Date(it)) }
    Page(t("About this container", "コンテナの情報", "容器信息"), back, d.name) { p -> Column(p) { val s = r ?: return@Column; fun or(k: String) = s[k].ifEmpty { unknown }
        val failed = s[Record.FAILED].split('|', limit = 3); val newer = Record.level(s) > Upgrade.LEVEL
        Group(t("State", "状態", "状态"), if (newer) t("Update Droidmony to start this container.", "Droidmonyを更新すると、このコンテナを起動できます。", "更新Droidmony后，即可启动此容器。") else if (due) t("The next start upgrades the system files for the Droidmony installed now. Apps and data stay as they are.", "次に起動したとき、システムファイルを現在のDroidmonyに合わせて更新します。アプリとデータはそのまま残ります。", "下次启动时，系统文件会更新到与当前Droidmony一致。应用和数据保持不变。") else null) {
            info(R.drawable.ic_check_circle, t("System files", "システムファイル", "系统文件"), if (newer) l.t("From a newer Droidmony", "新しいDroidmony用", "来自更新版本的Droidmony") else if (due) l.t("Upgrade waiting", "更新待ち", "等待更新") else l.t("Up to date", "最新", "已是最新"))
            info(R.drawable.ic_build, t("For Droidmony", "対応しているDroidmony", "对应的Droidmony"), or(Record.APP)); info(R.drawable.ic_account_tree, t("Format of the container", "コンテナの形式", "容器格式"), l.t("Version ${Record.level(s)}", "バージョン${Record.level(s)}", "版本${Record.level(s)}")) }
        if (failed.size == 3) Group(t("Last upgrade", "前回の更新", "上次更新"), Installer.cause(failed[2], l.say) + "\n" + Installer.plain(c, failed[2])) { info(R.drawable.ic_warning, t("Result", "結果", "结果"), l.t("Failed", "失敗", "失败")); info(R.drawable.ic_schedule, t("Time", "日時", "时间"), day(failed[0]) ?: unknown) }
        Group(t("Creation", "作成", "创建")) { info(R.drawable.ic_schedule, t("Created", "作成日時", "创建时间"), day(s[Record.MADE]) ?: unknown); info(R.drawable.ic_info, t("Droidmony at that time", "作成したときのDroidmony", "创建时的Droidmony"), or(Record.MADE_APP))
            val from = s[Record.FROM].let { l.device(it)?.name ?: it }; info(R.drawable.ic_layers, t("Made by", "作成方法", "创建方式"), when (s[Record.WAY]) { "net" -> l.t("Download", "ダウンロード", "下载"); "file" -> l.t("Package file", "ファイルから", "从文件"); "shared" -> l.t("System of “$from”", "「$from」のシステムを共有", "共享“$from”的系统"); "copy" -> l.t("Copy of “$from”", "「$from」の複製", "“$from”的副本"); else -> unknown })
            info(R.drawable.ic_phone_android, t("Android at that time", "作成したときのAndroid", "创建时的Android"), or(Record.ANDROID)); info(R.drawable.ic_memory, t("Its kernel", "作成したときのカーネル", "创建时的内核"), or(Record.KERNEL)) }
        Group(t("Firmware", "ファームウェア", "固件")) { info(R.drawable.ic_sell, t("Model", "機種", "机型"), s[Record.MODEL].ifEmpty { d.conf[Fleet.MODEL] }.ifEmpty { unknown }); info(R.drawable.ic_badge, t("Model numbers", "型番", "型号"), s[Record.CODES].replace(";", ", ").ifEmpty { unknown }); info(R.drawable.ic_info, "HarmonyOS", s[Record.VERSION].ifEmpty { version }.ifEmpty { unknown }); info(R.drawable.ic_description, t("Package", "パッケージ", "软件包"), or(Record.PACKAGE)) }
        val e = Record.events(s).reversed(); Group(t("Upgrades", "更新履歴", "更新记录"), if (e.isEmpty()) t("There has been no upgrade since it was made.", "作成してから更新はありません。", "创建后没有更新过。") else null) { for (x in e) info(R.drawable.ic_refresh, (if (x.from.isEmpty()) "" else x.from + " → ") + x.to, day("${x.at}") ?: "") }
    } } }
