// What the panel itself says: its head, its two pages, the state of a change.
#pragma once
#include "cunductor/words.h"

namespace cunductor::texts {

// ---- the head
inline constexpr Text kReadOnly{ "Read only", "只读", "唯讀", "読み取り専用" };
inline constexpr Text kGoAhead{ "Go ahead", "直接放行", "直接放行", "常に許可" };
inline constexpr Text kAllow{ "Allow this round", "放行这一轮", "放行這一輪", "この回を許可" };
inline constexpr Text kEndRound{ "End this round", "结束这一轮", "結束這一輪", "この回を終了" };
inline constexpr Text kStop{ "Stop", "停止", "停止", "停止" };
inline constexpr Text kBusyNow{ "Working…", "正在工作…", "正在工作…", "作業中…" };
inline constexpr Text kHistoryGrace{ "Please wait {0} s", "请再等 {0} 秒", "請再等 {0} 秒", "あと {0} 秒お待ちください" };
inline constexpr Text kKeepEditsApart{ "Pause edits to keep your history separate from AI edits.", "请暂停编辑，以免你的操作和 AI 的记录混在一起。", "請暫停編輯，以免你的操作和 AI 的紀錄混在一起。", "AI の操作履歴と混ざらないよう、編集をお待ちください。" };
inline constexpr Text kTaskFailed{ "Task failed", "操作失败", "操作失敗", "操作に失敗しました" };
inline constexpr Text kWorking{ "Working", "进行中", "進行中", "作業中" };
inline constexpr Text kIsWorking{ "{0}: working", "{0}：进行中", "{0}：進行中", "{0}：作業中" };
inline constexpr Text kSharingOff{ "Sharing is off", "共享已关闭", "共享已關閉", "共有はオフ" };
inline constexpr Text kWhereSharing{ "Settings > Mods > Cunductor", "设置 > Mods > Cunductor", "設定 > Mods > Cunductor", "設定 > Mods > Cunductor" };
inline constexpr Text kAsks{ "{0} asks to change", "{0} 请求改动", "{0} 請求變更", "{0} が変更を要求" };
inline constexpr Text kWaitsForControl{ "Move a control on {0}", "请调一下控件 · {0}", "請調一下控制項 · {0}", "コントロールを動かしてください · {0}" };
inline constexpr Text kAnAiClient{ "An AI client", "AI 工具", "AI 工具", "AI クライアント" };
inline constexpr Text kRoundAllowed{ "Round allowed", "本轮已放行", "本輪已放行", "この回は許可済み" };
inline constexpr Text kRoundAllowedOf{ "{0}: round allowed", "{0}：本轮已放行", "{0}：本輪已放行", "{0}：この回は許可済み" };

// ---- the list
inline constexpr Text kNoRounds{ "No changes yet", "还没有改动", "還沒有變更", "変更はまだありません" };
inline constexpr Text kElsewhere{ "Not the active project", "不是激活的工程", "不是目前使用中的專案", "有効なプロジェクトではありません" };

// ---- one round
inline constexpr Text kAllRounds{ "All rounds", "所有轮次", "所有輪次", "すべての回" };
inline constexpr Text kPutBackRound{ "Put back this round", "撤回这一轮", "撤回這一輪", "この回を元に戻す" };
inline constexpr Text kNewerOne{ "1 newer round goes back too", "较新的 1 轮也会撤回", "較新的 1 輪也會撤回", "新しい 1 回分も戻ります" };
inline constexpr Text kNewerMany{ "{0} newer rounds go back too", "较新的 {0} 轮也会撤回", "較新的 {0} 輪也會撤回", "新しい {0} 回分も戻ります" };
inline constexpr Text kAudioCheck{ "Check audio paths", "检查音频路径", "檢查音訊路徑", "音声パスを確認" };
inline constexpr Text kAudioQueued{ "Queued · Cancel", "已排队 · 取消", "已排程 · 取消", "待機中・取消" };
inline constexpr Text kAudioCheckTip{ "Ask the next AI client to check for temporary audio paths", "下次 AI 调用时提醒它检查临时音频路径", "下次 AI 呼叫時提醒它檢查暫存音訊路徑", "次の AI 呼び出しで一時音声ファイルのパス確認を依頼" };
inline constexpr Text kClearMarks{ "Clear highlights", "清除突出显示", "清除強調顯示", "強調表示を消去" };
inline constexpr Text kNoPutBack{ "Cannot be put back", "无法撤回", "無法撤回", "元に戻せません" };
inline constexpr Text kMoreRows{ "{0} more", "还有 {0} 项", "還有 {0} 項", "ほか {0} 件" };
inline constexpr Text kOpenPlugin{ "Open plug-in window", "打开插件窗口", "開啟外掛視窗", "プラグインウィンドウを開く" };
inline constexpr Text kNoName{ "(no name)", "（无名称）", "（無名稱）", "（名前なし）" };

// ---- the state of a change, at the right of its title
inline constexpr Text kOtherValue{ "Other value", "数值不同", "數值不同", "別の値" };
inline constexpr Text kInPart{ "Done in part", "部分完成", "部分完成", "一部完了" };
inline constexpr Text kFailed{ "Failed", "失败", "失敗", "失敗" };
inline constexpr Text kNotCertain{ "Not certain", "无法确定", "無法確定", "不明" };
inline constexpr Text kPuttingBack{ "Putting back", "撤回中", "撤回中", "元に戻しています" };
inline constexpr Text kPutBack{ "Put back", "已撤回", "已撤回", "元に戻しました" };
inline constexpr Text kNotPutBack{ "Not put back", "未撤回", "未撤回", "戻していません" };
inline constexpr Text kChangedSince{ "Changed since", "之后改过", "之後改過", "その後変更あり" };
inline constexpr Text kDeleted{ "Deleted", "已删除", "已刪除", "削除済み" };
inline constexpr Text kDeletes{ "Deletes", "将删除", "將刪除", "削除" };
inline constexpr Text kOverwritten{ "Overwritten", "已覆盖", "已覆寫", "上書き済み" };
inline constexpr Text kOverwrites{ "Overwrites", "将覆盖", "將覆寫", "上書き" };
// ... and under it, where the step says nothing itself
inline constexpr Text kLookYourself{ "Could not be read. Please check it in Cubase.", "无法读取，请在 Cubase 中查看。", "無法讀取，請在 Cubase 中查看。", "読み取れません。Cubase で確認してください。" };
inline constexpr Text kNowIs{ "Now: {0}", "现在：{0}", "現在：{0}", "現在：{0}" };

// ---- the two values of a dial
inline constexpr Text kBefore{ "Before", "之前", "之前", "変更前" };
inline constexpr Text kAsked{ "Asked", "要求", "要求", "指定値" };
inline constexpr Text kNew{ "New", "新值", "新值", "変更後" };
inline constexpr Text kNow{ "Now", "现在", "現在", "現在" };
inline constexpr Text kWas{ "Was", "曾为", "曾為", "以前" };

}  // namespace cunductor::texts
