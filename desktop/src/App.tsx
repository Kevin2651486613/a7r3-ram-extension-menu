import { useCallback, useEffect, useRef, useState } from "react";
import { backendCall, isTauri, onBackendEvent, pickFile, pickFolder } from "./api";

type LogLine = { id: number; time: string; text: string; kind: "log" | "ok" | "err" };
type EnvItem = { name: string; ok: boolean; detail: string };
type StepState = "pending" | "active" | "done" | "error";
type FailureInfo = { title: string; reason: string; suggestion: string; step?: number | null; detail?: string | null };

function errorDetail(text: string): string | null {
  const lines = String(text || "").split("\n").map((l) => l.trim()).filter(Boolean);
  for (let i = lines.length - 1; i >= 0; i--) {
    const ln = lines[i];
    if (/^\$ |^Using drivers|^Looking for Sony|^Querying mass storage|^Sony DSC is a camera/.test(ln)) continue;
    if (ln.startsWith("[*]") || ln.startsWith("[+]")) continue;
    return ln.replace(/^(\w*?(Error|Exception)):\s*/, "").slice(0, 220) || null;
  }
  return null;
}

function explainTextInner(text: string): FailureInfo {
  if (/ffmpeg/i.test(text)) {
    return { title: "缺少音频解码组件（FFmpeg）",
      reason: "MP3 解码需要 FFmpeg 组件，当前计算机未找到该组件；WAV 文件则无需此组件。",
      suggestion: "请将音频转换为 WAV 后再导入，或安装 FFmpeg 后重试。" };
  }
  if (/\.cube|LUT_3D/i.test(text)) {
    return { title: "无法解析该 .cube 滤镜文件",
      reason: "该文件可能不是有效的 3D LUT 文件，或内容不完整。",
      suggestion: "请更换确认完好的 .cube 文件后重试。" };
  }
  if (/not found|找不到|不存在/i.test(text)) {
    return { title: "未找到所选文件",
      reason: "所选文件或文件夹已不存在，可能已被移动或重命名。",
      suggestion: "请重新选择文件或文件夹后重试。" };
  }
  if (/start offset|beyond|太短/i.test(text)) {
    return { title: "所选音频片段不存在或过短",
      reason: "设置的起始时间已超过音频长度，或剩余片段过短。",
      suggestion: "请减小「从第几秒开始」的设置后重试。" };
  }
  return { title: "操作未成功",
    reason: "具体原因见下方运行日志。",
    suggestion: "请保持相机开机并勿断开数据线后重试；仍失败时，请将日志提供给开发者排查。" };
}
function explainText(text: string): FailureInfo {
  const f = explainTextInner(text);
  return { ...f, detail: f.detail ?? errorDetail(text) };
}

type View = "inject" | "lut" | "sfx" | "receive" | "status" | "update" | "manual";

const UPDATE_LABELS: Record<string, string> = {
  "prebuilt/demo_native_tab7_ram.so": "拓展菜单插件本体",
  "prebuilt/a7r3_fl4.ko": "滤镜核心模块",
  "prebuilt/a7r3_lut_probe.ko": "滤镜安全检查模块",
  "prebuilt/default-18.bin": "内置 18 种滤镜",
  "prebuilt/a7r3-log-rec709.zplook": "Log/HLG 还原滤镜包",
  "tools/a7r3_addon_console.py": "注入工具本体",
  "tools/deploy_ram.py": "注入部署脚本",
  "tools/win_usb_driver.py": "USB 驱动脚本",
  "tools/env_config.py": "环境配置脚本",
  "tools/cube_to_zplook.py": "滤镜转换脚本",
  "tools/export_sd_pack.py": "SD 卡打包脚本",
  "tools/win_driver/wdi-simple.exe": "Windows 临时驱动助手",
};

const HOOK_INFO: Record<string, { label: string; desc: string }> = {
  SDK_TAB7_ALIVE: { label: "后台服务", desc: "拓展功能的总开关，正在运行就说明插件活着" },
  SDK_TAB7_TEXT_HOOK: { label: "菜单文字", desc: "菜单标题能正常显示中文" },
  SDK_TAB7_MGR_HOOK: { label: "设置管理", desc: "菜单选项能打开、选择和保存" },
  SDK_TAB7_MLT_HOOK: { label: "第7大类标签", desc: "顶部第7个菜单标签能正常出现和切换" },
  SDK_TAB7_INSTALLED: { label: "拓展菜单", desc: "「拓展菜单」已经挂到相机原厂菜单里" },
  SDK_EV_HOOKS: { label: "曝光拨盘屏蔽", desc: "能挡住误碰曝光拨盘" },
  SDK_DUAL_HOOKS: { label: "水平仪双显", desc: "水平仪和直方图可以一起看" },
  SDK_PB_HOOKS: { label: "回放对焦框", desc: "看照片时能显示对焦位置" },
  SDK_SFX_INSTALL_OK: { label: "快门音效", desc: "自定义快门声音功能就绪" },
  SDK_MTOUCH_HOOKS: { label: "菜单触摸", desc: "用手指点菜单功能就绪" },
  SDK_MASK_INSTALLED: { label: "画幅遮罩", desc: "构图框功能就绪" },
  SDK_LUT_READY: { label: "滤镜 LUT", desc: "套滤镜功能就绪" },
  SDK_BULB14_READY: { label: "B门高画质", desc: "长曝光高画质功能就绪" },
  SDK_ASPECT43_READY: { label: "4:3 画幅", desc: "4:3 拍照选项就绪" },
  SDK_WIFI5G_READY: { label: "5GHz WiFi", desc: "高速无线功能就绪" },
  SDK_GYRO_LOG_READY: { label: "陀螺仪日志", desc: "以 60Hz 记录陀螺仪数据，可在 Gyroflow 中做防抖" },
};

const ENV_INFO: Record<string, { label: string; okDetail: string; badDetail: string }> = {
  "Prebuilt plugin .so": { label: "拓展菜单插件本体", okDetail: "已随包带好，这是菜单本体文件", badDetail: "缺失时就装不上菜单，请重新安装应用" },
  "Persistent entry loader": { label: "固化入口加载器（Beta）", okDetail: "固化安装时写入相机的入口库，已随包带好", badDetail: "缺失或版本不一致时固化（Beta）功能不可用，内存注入不受影响，请重新安装应用" },
  "LUT kernel module a7r3_fl4.ko": { label: "滤镜核心模块", okDetail: "套滤镜、B门、4:3 等功能要用它", badDetail: "缺失时滤镜等功能用不了，请重新安装应用" },
  "DMA accel module a7r3_dma.ko": { label: "DMA 加速模块（USB3 接收）", okDetail: "USB3 直连接收 cRAW 照片时使用", badDetail: "缺失时 USB3 直连接收可能不可用，内存注入不受影响，请重新安装应用" },
  "Read-only probe a7r3_lut_probe.ko": { label: "滤镜安全检查模块", okDetail: "启动滤镜前自动做安全检查", badDetail: "缺失时滤镜会被禁用，请重新安装应用" },
  "Default 18-look pack": { label: "内置 18 种滤镜", okDetail: "开箱就能选的 18 种颜色风格", badDetail: "内置滤镜没了，请重新安装应用" },
  "Log/HLG Rec.709 pack": { label: "Log/HLG 还原滤镜包", okDetail: "拍灰片时一键还原颜色用", badDetail: "缺失时 Log 还原包不可用，请重新安装应用" },
  "Windows driver helper": { label: "Windows 驱动小助手", okDetail: "注入时临时换驱动用，已随包带好", badDetail: "缺失时无法自动换驱动，请重新安装应用" },
  "Console tool": { label: "注入工具本体", okDetail: "实际执行注入的程序，已随包带好", badDetail: "缺失时无法注入，请重新安装应用" },
  "One-click script": { label: "一键注入脚本（桌面版不需要）", okDetail: "命令行版用的脚本", badDetail: "使用桌面应用点按钮注入即可，此项可忽略" },
  "Python package: keystone-engine": { label: "汇编小部件", okDetail: "已打包进应用，你不用自己安装", badDetail: "应用包内部件缺失，请重新安装应用" },
  "Python package: pyusb": { label: "USB 通信部件", okDetail: "已打包进应用，你不用自己安装", badDetail: "应用包内部件缺失，请重新安装应用" },
  "Python package: pycryptodomex": { label: "加密部件", okDetail: "已打包进应用，你不用自己安装", badDetail: "应用包内部件缺失，请重新安装应用" },
};

const STEPS = [
  "请求权限并补齐依赖",
  "校验预编译插件",
  "临时安装驱动",
  "切入服务模式",
  "生成双显载荷",
  "注入并校验钩子",
  "还原原生驱动",
];

const SOURCE_LABELS: Record<string, string> = {
  std: "创意风格",
  slog2: "S-Log2",
  slog3: "S-Log3",
  hlg: "HLG",
};

let logSeq = 0;
function now() {
  return new Date().toLocaleTimeString("zh-CN", { hour12: false });
}
function fmtDate(iso?: string): string {
  if (!iso) return "";
  const d = new Date(iso);
  if (Number.isNaN(d.getTime())) return String(iso).slice(0, 10);
  const pad = (v: number) => String(v).padStart(2, "0");
  return `${d.getFullYear()}-${pad(d.getMonth() + 1)}-${pad(d.getDate())}`;
}
function fmtSize(n?: number) {
  if (n === undefined || n === null) return "—";
  if (n < 1024) return `${n} B`;
  return `${(n / 1024).toFixed(1)} KB`;
}
function fmtBytes(n?: number) {
  if (n === undefined || n === null) return "—";
  if (n >= 1_000_000) return `${(n / 1_000_000).toFixed(1)} MB`;
  return fmtSize(n);
}

export default function App() {
  const [view, setView] = useState<View>("inject");
  const [connected, setConnected] = useState<boolean | null>(null);
  const [version, setVersion] = useState("");
  const [logs, setLogs] = useState<LogLine[]>([]);
  const [steps, setSteps] = useState<StepState[]>(STEPS.map(() => "pending"));
  const [envItems, setEnvItems] = useState<EnvItem[] | null>(null);
  const [camStatus, setCamStatus] = useState<any>(null);
  const [lutStatus, setLutStatus] = useState<any>(null);
  const [statusBusy, setStatusBusy] = useState(false);
  const [running, setRunning] = useState(false);
  const [lastResult, setLastResult] = useState<string>("—");
  const [failure, setFailure] = useState<FailureInfo | null>(null);
  const [lastRetry, setLastRetry] = useState<any>(null);
  const logBoxRef = useRef<HTMLDivElement>(null);

  // LUT workbench state
  const [cubes, setCubes] = useState<any[] | null>(null);
  const [lutBusy, setLutBusy] = useState(false);
  const [lutResult, setLutResult] = useState<any>(null);
  const [singleCube, setSingleCube] = useState("");
  const [singleSource, setSingleSource] = useState("auto");
  const [singleName, setSingleName] = useState("");
  const [lutDirPath, setLutDirPath] = useState("");

  // Shutter-sound workbench state
  const [sfxPath, setSfxPath] = useState("");
  const [sfxProbe, setSfxProbe] = useState<any>(null);
  const [sfxOutDir, setSfxOutDir] = useState("");
  const [sfxStart, setSfxStart] = useState("0");
  const [sfxDuration, setSfxDuration] = useState("0.65");
  const [sfxGain, setSfxGain] = useState("0");
  const [sfxNormalize, setSfxNormalize] = useState(true);
  const [sfxBusy, setSfxBusy] = useState(false);
  const [sfxResult, setSfxResult] = useState<any>(null);

  // Log drawer + GitHub updater state
  const [logOpen, setLogOpen] = useState(false);
  const [updateInfo, setUpdateInfo] = useState<any>(null);
  const [updateBusy, setUpdateBusy] = useState(false);

  // Persistent-entry (Flash) Beta state — double authorization required
  const [persistBusy, setPersistBusy] = useState(false);
  const [persistAck, setPersistAck] = useState(false);
  const [persistConfirm, setPersistConfirm] = useState("");
  const persistReady = persistAck && persistConfirm.trim() === "确认固化";

  // "Restore stock driver afterwards" options (default: ask at execution)
  const [injectRestore, setInjectRestore] = useState(false);
  const [persistRestore, setPersistRestore] = useState(false);

  // Homepage camera probe (read-only PnP), steps collapse, startup notice
  const [camProbe, setCamProbe] = useState<any>(null);
  const [stepsOpen, setStepsOpen] = useState(false);
  const [noticeOpen, setNoticeOpen] = useState(() => {
    try { return localStorage.getItem("a7r3_notice_dismissed") !== "1"; } catch { return true; }
  });
  const [noticeAck, setNoticeAck] = useState(false);
  const [noticeNoShow, setNoticeNoShow] = useState(false);
  const promptedUpdateSha = useRef<string | null>(null);
  const [confirmState, setConfirmState] = useState<{
    message: string; buttons: string[];
    resolve: (i: number) => void;
  } | null>(null);

  function confirmChoice(message: string, buttons: string[]): Promise<number> {
    return new Promise((resolve) => setConfirmState({ message, buttons, resolve }));
  }
  function confirmDialog(message: string, okText = "确定", cancelText = "取消"): Promise<boolean> {
    return confirmChoice(message, [cancelText, okText]).then((i) => i === 1);
  }
  function settleConfirm(i: number) {
    if (!confirmState) return;
    const resolve = confirmState.resolve;
    setConfirmState(null);
    resolve(i);
  }

  // Photo receive workbench (PTP watch + built-in FTP server)
  const [ptpOutDir, setPtpOutDir] = useState("");
  const [ptpArw, setPtpArw] = useState(true);
  const [ptpDng, setPtpDng] = useState(false);
  const [ptpPreview, setPtpPreview] = useState(false);
  const [ptpBusy, setPtpBusy] = useState(false);
  const [ptpRunning, setPtpRunning] = useState(false);
  const [ptpInfo, setPtpInfo] = useState<any>(null);
  const [ftpPort, setFtpPort] = useState("2121");
  const [ftpDir, setFtpDir] = useState("");
  const [ftpUser, setFtpUser] = useState("camera");
  const [ftpPass, setFtpPass] = useState("secret");
  const [ftpBusy, setFtpBusy] = useState(false);
  const [ftpRunning, setFtpRunning] = useState(false);
  const [ftpLanIp, setFtpLanIp] = useState("");
  const [ftpSsid, setFtpSsid] = useState("");
  const [ftpPsk, setFtpPsk] = useState("");
  const [ptpStatus, setPtpStatus] = useState<any>(null);
  const [ftpStatus, setFtpStatus] = useState<any>(null);

  const pushLog = useCallback((text: string, kind: LogLine["kind"] = "log") => {
    setLogs((prev) => [...prev.slice(-299), { id: ++logSeq, time: now(), text, kind }]);
  }, []);

  const applyFailure = useCallback((f: FailureInfo, retry: any) => {
    setFailure(f);
    setLastRetry(retry);
    if (retry?.kind === "run" && typeof f.step === "number" && f.step >= 0) {
      setSteps((prev) => prev.map((s, i) => (i === f.step ? "error" : s)));
    }
  }, []);

  const clearFailure = useCallback(() => {
    setFailure(null);
    setLastRetry(null);
  }, []);

  function scrollToLogs() {
    setLogOpen(true);
    requestAnimationFrame(() => {
      logBoxRef.current?.scrollTo({ top: logBoxRef.current.scrollHeight });
    });
  }

  useEffect(() => {
    if (logOpen) logBoxRef.current?.scrollTo({ top: logBoxRef.current.scrollHeight });
  }, [logs, logOpen]);

  const checkEnv = useCallback(async () => {
    try {
      const r = await backendCall("check_env");
      setEnvItems(r.items ?? []);
      const ok = (r.items ?? []).filter((i: EnvItem) => i.ok).length;
      pushLog(`环境检查完成：${ok}/${(r.items ?? []).length} 项就绪（Python ${r.python ?? "?"}）`);
    } catch (err) {
      const f = explainText(String(err));
      applyFailure(f, { kind: "env" });
      pushLog(`环境检查：${f.title}`, "err");
    }
  }, [pushLog, applyFailure]);

  const refreshCameraProbe = useCallback(async () => {
    try {
      const r = await backendCall("camera_probe");
      setCamProbe(r);
      return r;
    } catch {
      return null;
    }
  }, []);

  async function checkUpdate(manual = false) {
    setUpdateBusy(true);
    try {
      const r = await backendCall("update_check", { force: manual });
      setUpdateInfo(r);
      if (r?.exit_code === 1) {
        const f: FailureInfo = r.failure ?? explainText(r.output_tail ?? "update check failed");
        if (manual) applyFailure(f, { kind: "updateCheck" });
      } else if (manual) {
        pushLog(
          r.up_to_date
            ? "注入文件已经是最新版，不用更新。"
            : `发现新版：${r.changed?.length ?? 0} 个文件可以更新（GitHub 提交 ${r.latest_sha ?? "?"}）。`,
          "ok",
        );
      }
      if (r && !r.up_to_date && r.changed?.length) maybeOfferUpdate(r, manual);
      return r;
    } catch (err) {
      const f = explainText(String(err));
      if (manual) applyFailure(f, { kind: "updateCheck" });
      return null;
    } finally {
      setUpdateBusy(false);
    }
  }

  async function maybeOfferUpdate(r: any, forceOffer = false) {
    if (!r?.changed?.length) return;
    const sha = String(r.latest_sha ?? "");
    if (!forceOffer && promptedUpdateSha.current === sha) return;
    promptedUpdateSha.current = sha;
    const names = (r.changed as any[])
      .slice(0, 6)
      .map((c) => UPDATE_LABELS[c.path] ?? c.path)
      .join("、");
    const more = r.changed.length > 6 ? " 等" : "";
    if (await confirmDialog(
      `发现注入文件新版：${r.changed.length} 个文件（GitHub 提交 ${sha}）。\n\n${names}${more}。\n\n现在下载更新吗？将先全部下载并校验，再统一替换；失败自动恢复旧版本。`,
    )) {
      void applyUpdateCore();
    }
  }

  async function applyUpdate() {
    if (!(await confirmDialog("即将从 GitHub 下载最新注入文件并替换本机旧文件（替换前自动备份，失败自动恢复）。是否继续？"))) return;
    return applyUpdateCore();
  }

  async function applyUpdateCore() {
    setUpdateBusy(true);
    pushLog("—— 下载最新注入文件 ——");
    try {
      const r = await backendCall("update_apply");
      if (r?.exit_code === 1) {
        const f: FailureInfo = r.failure ?? explainText(r.output_tail ?? "update failed");
        applyFailure(f, { kind: "updateApply" });
        pushLog(`更新文件：${f.title}`, "err");
        return r;
      }
      clearFailure();
      pushLog(
        r.up_to_date
          ? "注入文件已经是最新版。"
          : `更新完成：${(r.updated ?? []).length} 个文件已替换为最新版。`,
        "ok",
      );
      await checkUpdate();
      await checkEnv();
      return r;
    } catch (err) {
      const f = explainText(String(err));
      applyFailure(f, { kind: "updateApply" });
      pushLog(`更新文件：${f.title}`, "err");
      return null;
    } finally {
      setUpdateBusy(false);
    }
  }

  useEffect(() => {
    const off = onBackendEvent((e) => {
      if (e.event === "log") {
        const line = String(e.data?.line ?? "");
        const kind: LogLine["kind"] = /OK|成功|Done|完成|\[Debug\]|\[6\.\d|\[3\.\d|\[2\.\d|\[1\.\d/.test(line) ? "ok"
          : /error|失败|错误|ERROR|Traceback/i.test(line) ? "err" : "log";
        pushLog(line, kind);
      } else if (e.event === "step") {
        const { index, status } = e.data ?? {};
        setSteps((prev) => prev.map((s, i) => (i === index ? (status as StepState) : s)));
      } else if (e.event === "ready") {
        pushLog("后端（Python sidecar）已就绪，方法：" + (e.data?.methods ?? []).join(", "));
      }
    });
    backendCall("ping")
      .then((r) => {
        setConnected(true);
        setVersion(r?.version ?? "");
        pushLog(`后端连接成功（版本 ${r?.version ?? "?"}）`);
        checkEnv();
        backendCall("update_check")
          .then((u) => {
            setUpdateInfo(u);
            if (u?.changed?.length) {
              pushLog(`发现注入文件新版：${u.changed.length} 个文件可更新。`);
              maybeOfferUpdate(u);
            }
          })
          .catch(() => {});
        refreshCameraProbe();
      })
      .catch((err) => {
        setConnected(false);
        const f = explainText(String(err));
        applyFailure({ title: "应用内部连接失败", reason: "界面和后台程序没能连上，可能是程序文件损坏或被杀毒软件拦截。", suggestion: "先关掉本应用重新打开一次；还不行就重新安装应用。" }, { kind: "reload" });
        pushLog(`后端连接：${f.title}`, "err");
      });
    return off;
  }, [checkEnv, pushLog]);

  async function run(method: string, label: string, opts?: { confirmText?: string; resetSteps?: boolean; params?: any }) {
    if (opts?.confirmText && !(await confirmDialog(opts.confirmText))) return;
    clearFailure();
    if (opts?.resetSteps) setSteps(STEPS.map(() => "pending"));
    setRunning(true);
    setLastResult("运行中…");
    pushLog(`—— ${label} ——`);
    try {
      const r = await backendCall(method, opts?.params ?? {});
      const code = r?.exit_code;
      if (code !== undefined && code !== null && code !== 0) {
        const f: FailureInfo = r?.failure ?? explainText(r?.output_tail ?? `${label} failed`);
        applyFailure(f, { kind: "run", method, label, opts });
        setLastResult(f.title);
        pushLog(`${label}：${f.title}`, "err");
        return r;
      }
      setLastResult(code === undefined || code === null ? "完成" : "成功完成");
      pushLog(`${label}：完成`, "ok");
      if (r?.output_tail) pushLog(r.output_tail.split("\n").slice(-12).join("\n"));
      if (method === "one_click" || method === "restore_driver" || method === "quit_plugin") {
        pushLog("正在自动验证相机插件状态…");
        await refreshCameraStatus(true);
        await refreshLutStatus(true);
        await refreshCameraProbe();
      }
      return r;
    } catch (err) {
      const f = explainText(String(err));
      applyFailure(f, { kind: "run", method, label, opts });
      setLastResult(f.title);
      pushLog(`${label}：${f.title}`, "err");
      return null;
    } finally {
      setRunning(false);
    }
  }

  // ---------- LUT workbench ----------
  async function scanLut() {
    setLutBusy(true);
    try {
      const r = await backendCall("lut_scan");
      setCubes(r.cubes ?? []);
      pushLog(`扫描 lut_cubes/：找到 ${r.count ?? 0} 个 .cube（numpy ${r.numpy_available ? "可用" : "不可用"}）`);
    } catch (err) {
      const f = explainText(String(err));
      applyFailure(f, { kind: "lutScan" });
      pushLog(`扫描滤镜文件：${f.title}`, "err");
    } finally {
      setLutBusy(false);
    }
  }

  async function convertLut(mode: string, params: any = {}) {
    setLutBusy(true);
    setLutResult(null);
    pushLog(`—— LUT 转换（${mode}）——`);
    try {
      const r = await backendCall("lut_convert", { mode, ...params });
      if (r.exit_code !== undefined && r.exit_code !== null && r.exit_code !== 0) {
        const f: FailureInfo = r.failure ?? explainText(r.output_tail ?? "lut convert failed");
        setLutResult({ error: f.title, failure: f });
        applyFailure(f, { kind: "lutConvert", mode, params });
        pushLog(`滤镜转换：${f.title}`, "err");
      } else {
        clearFailure();
        setLutResult(r);
        pushLog(`滤镜转换完成：${r.output_path ?? ""}（${fmtSize(r.output_size)}）`, "ok");
      }
    } catch (err) {
      const f = explainText(String(err));
      setLutResult({ error: f.title, failure: f });
      applyFailure(f, { kind: "lutConvert", mode, params });
      pushLog(`滤镜转换：${f.title}`, "err");
    } finally {
      setLutBusy(false);
    }
  }

  async function pickSingleCube() {
    try {
      const picked = await pickFile(["cube"]);
      if (picked) setSingleCube(picked);
      else if (!isTauri()) pushLog("浏览器预览模式不能选择本机文件，请在 lut_cubes/ 放好 .cube 后用整包转换，或打开桌面应用选择文件。", "err");
    } catch (err) {
      const f = explainText(String(err));
      applyFailure(f, { kind: "pickCube" });
      pushLog(`选择文件：${f.title}`, "err");
    }
  }

  async function pickLutFolder() {
    try {
      const picked = await pickFolder();
      if (picked) setLutDirPath(picked);
      else if (!isTauri()) pushLog("浏览器预览模式不能选择本机文件夹，请打开桌面应用。", "err");
    } catch (err) {
      const f = explainText(String(err));
      applyFailure(f, { kind: "pickFolder" });
      pushLog(`选择文件夹：${f.title}`, "err");
    }
  }

  // ---------- Shutter-sound workbench ----------
  async function pickAudio() {
    let picked: string | null = null;
    try {
      picked = await pickFile(["mp3", "wav"]);
    } catch (err) {
      const f = explainText(String(err));
      applyFailure(f, { kind: "pickAudio" });
      pushLog(`选择音频文件：${f.title}`, "err");
      return;
    }
    if (!picked) {
      if (!isTauri()) pushLog("浏览器预览模式不能选择本机文件，请打开桌面应用选择 MP3/WAV。", "err");
      return;
    }
    setSfxPath(picked);
    setSfxResult(null);
    try {
      const info = await backendCall("sfx_probe", { path: picked });
      setSfxProbe(info);
      pushLog(`音频信息：${info.format ?? "?"} ${info.sample_rate ?? "?"} Hz ${info.channels ? `${info.channels} 声道 ` : ""}${info.duration_sec ?? "?"} 秒`);
    } catch (err) {
      setSfxProbe(null);
      const f = explainText(String(err));
      applyFailure(f, { kind: "pickAudio" });
      pushLog(`读取音频信息：${f.title}`, "err");
    }
  }

  async function pickOutDir() {
    try {
      const picked = await pickFolder();
      if (picked) setSfxOutDir(picked);
    } catch (err) {
      const f = explainText(String(err));
      applyFailure(f, { kind: "pickOutDir" });
      pushLog(`选择输出文件夹：${f.title}`, "err");
    }
  }

  async function convertSfx() {
    if (!sfxPath) {
      pushLog("请先选择一个 MP3 或 WAV 文件。", "err");
      return;
    }
    setSfxBusy(true);
    setSfxResult(null);
    pushLog("—— 快门音效转换 ——");
    try {
      const r = await backendCall("sfx_convert", {
        input_path: sfxPath,
        output_dir: sfxOutDir || undefined,
        start_sec: parseFloat(sfxStart) || 0,
        duration_sec: parseFloat(sfxDuration) || 0.65,
        gain_db: parseFloat(sfxGain) || 0,
        normalize: sfxNormalize,
      });
      if (r.exit_code !== undefined && r.exit_code !== null && r.exit_code !== 0) {
        const f: FailureInfo = r.failure ?? explainText(r.output_tail ?? "sfx convert failed");
        setSfxResult({ error: f.title, failure: f });
        applyFailure(f, { kind: "sfxConvert" });
        pushLog(`声音转换：${f.title}`, "err");
      } else {
        clearFailure();
        setSfxResult(r);
        pushLog(`转换完成：${r.output_path}（${r.output_duration_sec} 秒，峰值 ${r.peak_in} → ${r.peak_out}）`, "ok");
      }
    } catch (err) {
      const f = explainText(String(err));
      setSfxResult({ error: f.title, failure: f });
      applyFailure(f, { kind: "sfxConvert" });
      pushLog(`声音转换：${f.title}`, "err");
    } finally {
      setSfxBusy(false);
    }
  }

  async function refreshCameraStatus(silent = false) {
    if (statusBusy) return;
    setStatusBusy(true);
    try {
      const r = await backendCall("status");
      if (r?.parsed) {
        setCamStatus(r.parsed);
        const p = r.parsed;
        if (r.exit_code !== undefined && r.exit_code !== null && r.exit_code !== 0) {
          const f: FailureInfo = r.failure ?? explainText(r.output_tail ?? "status failed");
          if (!silent) applyFailure(f, { kind: "camera" });
          pushLog(`相机状态：${f.title}`, "err");
        } else {
          clearFailure();
          pushLog(
            p.connected
              ? p.plugin === "running"
                ? "相机状态：插件正在运行"
                : "相机状态：插件尚未装进相机"
              : "相机状态：相机尚未连上",
            p.connected && p.plugin === "running" ? "ok" : "log",
          );
        }
      } else {
        const f = explainText(r?.output_tail ?? "status failed");
        if (!silent) applyFailure(f, { kind: "camera" });
        pushLog(`相机状态：${f.title}`, "err");
      }
      return r;
    } catch (err) {
      const f = explainText(String(err));
      if (!silent) applyFailure(f, { kind: "camera" });
      pushLog(`相机状态：${f.title}`, "err");
      return null;
    } finally {
      setStatusBusy(false);
    }
  }

  async function refreshLutStatus(silent = false) {
    if (statusBusy) return;
    setStatusBusy(true);
    try {
      const r = await backendCall("lut_stat");
      if (r?.parsed && (r.exit_code === 0 || r.exit_code === undefined)) {
        setLutStatus(r.parsed);
        clearFailure();
        pushLog(
          r.parsed.fl4_loaded ? "滤镜状态：滤镜模块已加载" : "滤镜状态：滤镜模块尚未加载",
          r.parsed.fl4_loaded ? "ok" : "log",
        );
      } else {
        const f: FailureInfo = r?.failure ?? explainText(r?.output_tail ?? "lut-stat failed");
        if (!silent) applyFailure(f, { kind: "lutstat" });
        pushLog(`滤镜状态：${f.title}`, "err");
      }
      return r;
    } catch (err) {
      const f = explainText(String(err));
      if (!silent) applyFailure(f, { kind: "lutstat" });
      pushLog(`滤镜状态：${f.title}`, "err");
      return null;
    } finally {
      setStatusBusy(false);
    }
  }

  async function retryFailure() {
    const r = lastRetry;
    if (!r) return;
    clearFailure();
    if (r.kind === "camera") return refreshCameraStatus();
    if (r.kind === "lutstat") return refreshLutStatus();
    if (r.kind === "env") return checkEnv();
    if (r.kind === "lutScan") return scanLut();
    if (r.kind === "lutConvert") return convertLut(r.mode, r.params ?? {});
    if (r.kind === "sfxConvert") return convertSfx();
    if (r.kind === "pickCube") return pickSingleCube();
    if (r.kind === "pickAudio") return pickAudio();
    if (r.kind === "pickFolder") return pickLutFolder();
    if (r.kind === "pickOutDir") return pickOutDir();
    if (r.kind === "persistCheck") return persistentAction("check");
    if (r.kind === "persistInstall") return persistentAction("install");
    if (r.kind === "persistRestore") return persistentAction("restore");
    if (r.kind === "ptpInfo") return ptpInfoAction();
    if (r.kind === "ptpStart") return ptpStart();
    if (r.kind === "ftpStart") return ftpStart();
    if (r.kind === "ftpGen") return ftpGenConfig();
    if (r.kind === "updateCheck") return checkUpdate(true);
    if (r.kind === "updateApply") return applyUpdate();
    if (r.kind === "reload") { window.location.reload(); return; }
    if (r.kind === "run") return run(r.method, r.label, r.opts);
  }

  async function persistentAction(action: "check" | "install" | "restore") {
    if (persistBusy) return;
    const writeActions = action !== "check";
    if (writeActions && !persistReady) {
      pushLog("固化操作需要先完成风险确认。", "err");
      return;
    }
    let restoreChosen = false;
    if (writeActions) {
      const baseMsg = action === "restore"
        ? "即将回滚固化入口：删除相机 /etc/ld.so.preload 与 /etc/A7R3PRE.SO（闪存写入操作）。请确认电量充足、数据线连接稳定。是否继续？"
        : "即将执行固化安装：将向相机闪存写入入口库、启用开机预加载并清零 nflasha5 头部 64 字节。安装前会自动备份，前置自检失败将中止写入。固化后仍需冷重启生效。请确认电量充足（建议 50% 以上）、数据线连接稳定。是否继续？";
      if (action === "install" && !persistRestore) {
        const c = await confirmChoice(
          `${baseMsg}\n\n是否在固化完成后还原为原厂 USB 驱动？不还原则保持临时驱动连接（之后可手动点击「恢复驱动」）。`,
          ["取消", "不还原，继续执行", "完成后还原并继续"],
        );
        if (c === 0) return;
        restoreChosen = c === 2;
      } else {
        if (!(await confirmDialog(baseMsg))) return;
        restoreChosen = action === "install" && persistRestore;
      }
    }
    setPersistBusy(true);
    clearFailure();
    pushLog(`—— ${action === "check" ? "检查固化状态" : action === "install" ? "执行固化安装" : "回滚固化入口"} ——`);
    try {
      const r = await backendCall("persistent_entry", {
        action,
        approved_flash: writeActions,
        restore_after: restoreChosen,
      });
      const code = r?.exit_code;
      if (code !== undefined && code !== null && code !== 0) {
        const f: FailureInfo = r?.failure ?? explainText(r?.output_tail ?? "persistent entry failed");
        applyFailure(f, { kind: action === "check" ? "persistCheck" : action === "install" ? "persistInstall" : "persistRestore" });
        pushLog(`${action === "check" ? "检查固化状态" : "固化操作"}：${f.title}`, "err");
        return r;
      }
      pushLog(action === "check" ? "固化状态检查完成。" : "固化操作完成。", "ok");
      if (r?.output_tail) pushLog(r.output_tail.split("\n").slice(-12).join("\n"));
      if (action === "install") await offerSdCardFolder();
      return r;
    } catch (err) {
      const f = explainText(String(err));
      applyFailure(f, { kind: action === "check" ? "persistCheck" : action === "install" ? "persistInstall" : "persistRestore" });
      pushLog(`固化操作：${f.title}`, "err");
      return null;
    } finally {
      setPersistBusy(false);
    }
  }

  async function openSdCardFolder() {
    try {
      const r = await backendCall("sd_card", { action: "open" });
      if (r?.opened) {
        pushLog(`已打开文件夹：${r.path}。请将其中所有文件复制到 SD 卡根目录。`, "ok");
      } else {
        pushLog(`打开文件夹失败：${r?.output_tail ?? "未知错误"}`, "err");
      }
      return r;
    } catch (err) {
      pushLog(`打开文件夹失败：${explainText(String(err)).title}`, "err");
      return null;
    }
  }

  async function offerSdCardFolder() {
    try {
      const info = await backendCall("sd_card", { action: "info" });
      if (!info?.exists) return;
      const names = (info.entries ?? []).map((e: any) => e.name).join("、") || "（空）";
      const msg = `固化安装流程已完成。\n\n接下来请将以下文件夹内的所有文件复制到 SD 卡根目录：\n${info.path}\n\n文件夹包含：${names}。\n\n是否立即打开该文件夹？`;
      if (await confirmDialog(msg)) await openSdCardFolder();
    } catch {
      // Non-fatal: the standalone button remains available in the Beta panel.
    }
  }

  function goto(view: View, anchorId?: string) {
    setView(view);
    if (view === "lut" && cubes === null) scanLut();
    if (view === "inject" && !envItems) checkEnv();
    if (view === "status") {
      if (!camStatus) refreshCameraStatus();
      if (!lutStatus) refreshLutStatus();
      if (!envItems) checkEnv();
    }
    if (view === "update" && !updateInfo) checkUpdate();
    if (view === "receive") refreshReceiveStatus();
    if (anchorId) {
      setTimeout(() => {
        document.getElementById(anchorId)?.scrollIntoView({ behavior: "smooth", block: "start" });
      }, 80);
    }
  }

  async function refreshReceiveStatus() {
    try {
      const a = await backendCall("ptp", { action: "status" });
      setPtpRunning(!!a?.running);
      setPtpStatus(a);
    } catch { /* keep last state */ }
    try {
      const b = await backendCall("ftp", { action: "status" });
      setFtpRunning(!!b?.running);
      setFtpStatus(b);
      if (b?.lan_ip) setFtpLanIp(b.lan_ip);
    } catch { /* keep last state */ }
  }

  async function openReceiveFolder(path: string, label: string) {
    try {
      const r = await backendCall("open_folder", { path });
      if (r?.opened) {
        pushLog(`已打开${label}：${r.path}`, "ok");
      } else {
        pushLog(`打开${label}失败：${r?.output_tail ?? "未知错误"}`, "err");
      }
      return r;
    } catch (err) {
      pushLog(`打开${label}失败：${explainText(String(err)).title}`, "err");
      return null;
    }
  }

  useEffect(() => {
    if (view !== "receive") return;
    refreshReceiveStatus();
    const t = setInterval(() => { void refreshReceiveStatus(); }, 2000);
    return () => clearInterval(t);
  }, [view]);

  useEffect(() => {
    if (view !== "inject") return;
    void refreshCameraProbe();
    const t = setInterval(() => { void refreshCameraProbe(); }, 5000);
    return () => clearInterval(t);
  }, [view, refreshCameraProbe]);

  async function ptpInfoAction() {
    if (ptpBusy) return;
    setPtpBusy(true);
    clearFailure();
    try {
      const r = await backendCall("ptp", { action: "info" });
      setPtpInfo(r);
      if (r?.exit_code) {
        const f: FailureInfo = r.failure ?? explainText(r.output_tail ?? "ptp info failed");
        applyFailure(f, { kind: "ptpInfo" });
        pushLog(`检测相机：${f.title}`, "err");
      } else {
        pushLog("已读取相机设备信息，见下方结果。", "ok");
      }
      return r;
    } catch (err) {
      const f = explainText(String(err));
      applyFailure(f, { kind: "ptpInfo" });
      pushLog(`检测相机：${f.title}`, "err");
      return null;
    } finally {
      setPtpBusy(false);
    }
  }

  async function ptpStart() {
    if (ptpBusy || ptpRunning) return;
    setPtpBusy(true);
    clearFailure();
    try {
      const r = await backendCall("ptp", {
        action: "start",
        out_dir: ptpOutDir || undefined,
        watch_arw: ptpArw,
        watch_dng: ptpDng,
        watch_preview: ptpPreview,
      });
      setPtpRunning(!!r?.running);
      pushLog(r?.running ? `照片接收已启动，输出目录：${r.out_dir}` : "照片接收启动失败，请看下方日志。", r?.running ? "ok" : "err");
      return r;
    } catch (err) {
      const f = explainText(String(err));
      applyFailure(f, { kind: "ptpStart" });
      pushLog(`照片接收：${f.title}`, "err");
      return null;
    } finally {
      setPtpBusy(false);
    }
  }

  async function ptpStop() {
    if (ptpBusy) return;
    setPtpBusy(true);
    try {
      await backendCall("ptp", { action: "stop" });
      setPtpRunning(false);
      pushLog("照片接收已停止。", "ok");
    } catch (err) {
      pushLog(`停止照片接收失败：${explainText(String(err)).title}`, "err");
    } finally {
      setPtpBusy(false);
    }
  }

  async function ftpStart() {
    if (ftpBusy || ftpRunning) return;
    setFtpBusy(true);
    clearFailure();
    try {
      const r = await backendCall("ftp", {
        action: "start",
        port: parseInt(ftpPort, 10) || 2121,
        dir: ftpDir || undefined,
        user: ftpUser,
        pass: ftpPass,
      });
      setFtpRunning(!!r?.running);
      if (r?.lan_ip) setFtpLanIp(r.lan_ip);
      pushLog(
        r?.running
          ? `FTP 接收服务器已启动：${r.lan_ip}:${r.port}，接收目录 ${r.dir}`
          : "FTP 接收服务器启动失败，请看下方日志。",
        r?.running ? "ok" : "err",
      );
      return r;
    } catch (err) {
      const f = explainText(String(err));
      applyFailure(f, { kind: "ftpStart" });
      pushLog(`启动 FTP 服务器：${f.title}`, "err");
      return null;
    } finally {
      setFtpBusy(false);
    }
  }

  async function ftpStop() {
    if (ftpBusy) return;
    setFtpBusy(true);
    try {
      await backendCall("ftp", { action: "stop" });
      setFtpRunning(false);
      pushLog("FTP 接收服务器已停止。", "ok");
    } catch (err) {
      pushLog(`停止 FTP 服务器失败：${explainText(String(err)).title}`, "err");
    } finally {
      setFtpBusy(false);
    }
  }

  async function ftpGenConfig() {
    if (ftpBusy) return;
    setFtpBusy(true);
    try {
      const r = await backendCall("ftp", {
        action: "gen_config",
        port: parseInt(ftpPort, 10) || 2121,
        user: ftpUser,
        pass: ftpPass,
        ssid: ftpSsid,
        psk: ftpPsk,
      });
      if (r?.written) {
        pushLog(`已生成相机 FTP 配置：${r.written}（host=${r.host}, port=${r.port}）。请将 sd_card 文件夹内文件复制到 SD 卡根目录。`, "ok");
      }
      return r;
    } catch (err) {
      const f = explainText(String(err));
      applyFailure(f, { kind: "ftpGen" });
      pushLog(`生成 FTP 配置：${f.title}`, "err");
      return null;
    } finally {
      setFtpBusy(false);
    }
  }

  async function pickReceiveDir(setter: (v: string) => void) {
    try {
      const picked = await pickFolder();
      if (picked) setter(picked);
    } catch (err) {
      const f = explainText(String(err));
      applyFailure(f, { kind: "pickFolder" });
      pushLog(`选择文件夹：${f.title}`, "err");
    }
  }

  const envOkCount = envItems?.filter((i) => i.ok).length ?? 0;
  const envTotal = envItems?.length ?? 0;

  const errCount = logs.filter((l) => l.kind === "err").length;
  const lastLog = logs[logs.length - 1];
  const todayErr = errCount;
  const logDrawer = (
    <div className={`log-drawer ${logOpen ? "open" : ""}`}>
      <button type="button" className="log-bar" onClick={() => setLogOpen(!logOpen)}>
        <span className={`log-dot ${todayErr ? "err" : ""}`} />
        <span className="log-bar-title">运行日志{todayErr ? `（${todayErr} 条出错）` : ""}</span>
        {!logOpen && <span className="log-bar-preview">{lastLog ? lastLog.text.split("\n")[0] : "暂无日志，出错或进度会显示在这里"}</span>}
        <span className="log-bar-toggle">{logOpen ? "收起 ▾" : "展开 ▸"}</span>
      </button>
      {logOpen && (
        <div className="terminal" ref={logBoxRef}>
          {logs.length === 0 && <div className="term-empty">暂无日志。操作的进度和输出会出现在这里。</div>}
          {logs.map((l) => (
            <div key={l.id} className={`term-line ${l.kind}`}>
              <span className="term-time">{l.time}</span>
              <span className="term-text">{l.text}</span>
            </div>
          ))}
          {logs.length > 0 && (
            <div className="log-foot">
              <button type="button" className="btn-text" onClick={() => setLogs([])}>清空日志</button>
            </div>
          )}
        </div>
      )}
    </div>
  );

  const viewTitles: Record<View, string> = {
    inject: "一键注入",
    lut: "滤镜 LUT 转换",
    sfx: "快门声音转换",
    receive: "照片接收",
    status: "状态",
    update: "更新",
    manual: "操作手册",
  };
  const viewTitle = viewTitles[view];
  const viewSubs: Record<View, string> = {
    inject: "连接相机后一键注入拓展菜单，注入完成后自动验证结果",
    lut: ".cube 滤镜文件转换为相机可用的 .zplook 包",
    sfx: "将 MP3/WAV 音频转换为相机支持的快门音效格式",
    receive: "USB3 直连接收 cRAW 照片，或用内置 FTP 服务器接收相机上传",
    status: "电脑环境完整性、相机与插件运行状态、滤镜状态一览",
    update: "从 GitHub 获取最新注入文件（插件、滤镜模块、脚本与卡包）",
    manual: "按顺序完成首次准备、注入、验证与恢复，以及各工作台的操作步骤",
  };
  const viewSub = (view === "inject" && !isTauri())
    ? "浏览器预览模式：真机功能请打开桌面应用"
    : viewSubs[view];

  // ---- 相机状态页的派生文案 ----
  const cam = camStatus;
  const camHero = !cam
    ? { mod: "idle", title: "尚未查询相机状态", desc: "点击「刷新相机状态」，确认拓展插件是否已在相机内运行。" }
    : !cam.connected
      ? { mod: "bad", title: "未检测到相机", desc: "计算机未检测到相机。请确认相机已开机并正确连接直连数据线，然后点击「刷新相机状态」重试。" }
      : cam.plugin === "running"
        ? { mod: "ok", title: "拓展插件正在相机内运行", desc: "拓展插件已在相机内正常运行。下表绿色标记表示功能已就绪，灰色标记表示尚未就绪。" }
        : cam.plugin === "not_deployed"
          ? { mod: "idle", title: "插件尚未安装", desc: "相机已连接，但拓展插件尚未安装。请前往「一键注入」页完成注入后，再返回此处确认。" }
          : { mod: "idle", title: "插件状态未知", desc: "本次未能确认插件安装状态，请点击「刷新相机状态」重试。" };
  const camPluginText = !cam
    ? "尚未查询"
    : !cam.connected
      ? "相机未连接"
      : cam.plugin === "running"
        ? "运行中"
        : cam.plugin === "not_deployed"
          ? "尚未安装"
          : "状态未知";
  const camHookEntries = cam ? Object.entries(HOOK_INFO) : [];
  const camHooks = (cam?.hooks ?? {}) as Record<string, boolean>;

  // ---- LUT 状态页的派生数据 ----
  const lut = lutStatus;
  const lutIndicators: { key: string; label: string; on: boolean }[] = lut
    ? [
        { key: "bulb14", label: "B 门高画质", on: !!lut.indicators?.bulb14 },
        { key: "a43", label: "4:3 画幅", on: !!lut.indicators?.a43 },
        { key: "vid", label: "视频增强总开关", on: !!lut.indicators?.vid },
        { key: "st", label: "STAPLE 追踪", on: !!lut.indicators?.st },
      ]
    : [];
  const lutAbiText = !lut
    ? "—"
    : lut.abi === 2
      ? "新版接口（当前款）"
      : lut.abi === 1
        ? "旧版接口"
        : "未知版本";

  // ---- 环境检查页的结论（关键项判定）----
  const CRITICAL_ENV = [
    "Prebuilt plugin .so",
    "LUT kernel module a7r3_fl4.ko",
    "Windows driver helper",
    "Console tool",
    "Python package: keystone-engine",
    "Python package: pyusb",
    "Python package: pycryptodomex",
  ];
  const envCriticalFound = (envItems ?? []).filter((i) => CRITICAL_ENV.includes(i.name));
  const envCritical =
    envCriticalFound.length > 0
      ? envCriticalFound
      : (envItems ?? []).filter((i) => i.name !== "One-click script" && !i.name.includes("一键注入脚本"));
  const envCriticalOk = envCritical.length > 0 && envCritical.every((i) => i.ok);
  const cameraConnected = !!(camProbe?.connected || cam?.connected);

  async function startInject() {
    if (running || !envCriticalOk || !cameraConnected) return;
    const baseMsg = "即将对已连接的相机执行真机注入：此过程会临时切换 USB 驱动并进入服务模式。\n\n请逐项确认：相机型号为 ILCE-7RM3 且固件为 v3.10、电量充足、使用直连数据线（不要经扩展坞），USB 连接模式为「大容量存储」；注入过程中请保持相机开机，不要断开数据线。";
    let restoreChosen = false;
    if (injectRestore) {
      if (!(await confirmDialog(`${baseMsg}\n\n已勾选「完成后还原驱动」：全部步骤完成后将自动还原为原厂 USB 驱动。`))) return;
      restoreChosen = true;
    } else {
      const c = await confirmChoice(
        `${baseMsg}\n\n是否在注入完成后还原为原厂 USB 驱动？不还原则保持临时驱动连接，方便随后查询状态（之后可手动点击「恢复驱动」）。`,
        ["取消", "不还原，继续执行", "完成后还原并继续"],
      );
      if (c === 0) return;
      restoreChosen = c === 2;
    }
    await run("one_click", "真机一键注入", {
      resetSteps: true,
      params: { keep_driver: !restoreChosen },
    });
  }

  // ---- 注入文件更新的派生状态 ----
  const updateChanged: any[] = updateInfo?.changed ?? [];
  const updateAvailable = !!updateInfo && updateInfo.exit_code !== 1 && !updateInfo.up_to_date && updateChanged.length > 0;
  const injected = steps.filter((s) => s === "done").length;
  const currentStepIdx = (() => {
    const a = steps.findIndex((s) => s === "active");
    if (a >= 0) return a;
    const e = steps.findIndex((s) => s === "error");
    if (e >= 0) return e;
    const p = steps.findIndex((s) => s === "pending");
    return p >= 0 ? p : steps.length - 1;
  })();
  const currentStepLabel = steps.every((s) => s === "done")
    ? "全部步骤已完成"
    : steps[currentStepIdx] === "error"
      ? `${STEPS[currentStepIdx]}（失败）`
      : STEPS[currentStepIdx];

  return (
    <div className="layout">
      <aside className="sidebar">
        <div className="brand">
          <div className="brand-mark">A7</div>
          <div>
            <div className="brand-title">A7R3 拓展工具</div>
            <div className="brand-sub">纯内存注入 · 无需刷机</div>
          </div>
        </div>
        <nav className="nav">
          <button type="button" className={`nav-item ${view === "inject" ? "active" : ""}`} onClick={() => goto("inject")}>
            <span className="nav-ico">①</span>一键注入
          </button>
          <button type="button" className={`nav-item ${view === "lut" ? "active" : ""}`} onClick={() => goto("lut")}>
            <span className="nav-ico">②</span>滤镜 LUT
          </button>
          <button type="button" className={`nav-item ${view === "sfx" ? "active" : ""}`} onClick={() => goto("sfx")}>
            <span className="nav-ico">③</span>快门声音
          </button>
          <button type="button" className={`nav-item ${view === "receive" ? "active" : ""}`} onClick={() => goto("receive")}>
            <span className="nav-ico">④</span>照片接收
          </button>
          <button type="button" className={`nav-item ${view === "status" ? "active" : ""}`} onClick={() => goto("status")}>
            <span className="nav-ico">◈</span>状态
          </button>
          <button type="button" className={`nav-item ${view === "update" ? "active" : ""}`} onClick={() => goto("update")}>
            <span className="nav-ico">↻</span>更新
            {updateAvailable && <span className="nav-badge" title="注入文件有新版">新版</span>}
          </button>
          <button type="button" className={`nav-item ${view === "manual" ? "active" : ""}`} onClick={() => goto("manual")}>
            <span className="nav-ico">▤</span>操作手册
          </button>
        </nav>
        <div className="sidebar-foot">
          <div className="hint">适用相机：ILCE-7RM3，系统 v3.10。注入前请确认电量充足、用直连数据线。</div>
        </div>
      </aside>

      <main className="main">
        <header className="topbar">
          <div>
            <h1>{viewTitle}</h1>
            <p>{viewSub}</p>
          </div>
          <span className={`pill ${connected ? "ok" : connected === false ? "bad" : ""}`}>
            <span className="dot" />
            {connected === null ? "程序启动中…" : connected ? `运行正常${version ? ` · ${version}` : ""}` : "应用启动失败，请重新启动应用"}
          </span>
        </header>

        {failure && (
          <section className="failure-card" role="alert">
            <div className="failure-icon">!</div>
            <div className="failure-body">
              <h3>操作未成功：{failure.title}</h3>
              <p>{failure.reason}</p>
              <p className="failure-suggestion"><b>处理建议：</b>{failure.suggestion}</p>
              {failure.detail && <p className="failure-detail">日志关键行：{failure.detail}</p>}
              {lastRetry?.kind === "run" && typeof failure.step === "number" && failure.step >= 0 && STEPS[failure.step] && (
                <p className="failure-detail">出错步骤：{STEPS[failure.step]}</p>
              )}
              <div className="hero-actions">
                {lastRetry && (
                  <button type="button" className="btn primary" disabled={running || statusBusy || lutBusy || sfxBusy || ptpBusy || ftpBusy} onClick={retryFailure}>
                    重新尝试
                  </button>
                )}
                <button type="button" className="btn ghost" onClick={scrollToLogs}>查看详细日志</button>
                <button type="button" className="btn ghost" onClick={() => { setFailure(null); setLastRetry(null); }}>收起</button>
              </div>
            </div>
          </section>
        )}

        {view === "inject" && (
          <>
            <section className="overview">
              <div className="ov-card clickable" onClick={() => goto("status", "status-env")}>
                <div className="ov-title">电脑环境</div>
                <div className={`ov-state ${!envItems ? "idle" : envCriticalOk ? "ok" : "bad"}`}>
                  {!envItems ? "尚未检查" : envCriticalOk ? "✓ 必备组件完整" : "✗ 必备组件缺失"}
                </div>
                <button type="button" className="btn small" disabled={running} onClick={(e) => { e.stopPropagation(); void checkEnv(); }}>重新检查</button>
              </div>
              <div className="ov-card clickable" onClick={() => goto("status", "status-camera")}>
                <div className="ov-title">相机连接状态</div>
                <div className={`ov-state ${camProbe?.connected ? "ok" : "idle"}`}>
                  {!camProbe
                    ? "尚未检测"
                    : !camProbe.connected
                      ? "相机未连接"
                      : camProbe.primary?.mode === "service"
                        ? "相机已连接（服务模式）"
                        : camProbe.primary?.mode === "ptp"
                          ? "相机已连接（PC Remote）"
                          : "相机已连接"}
                </div>
                {camProbe?.primary && (
                  <>
                    <div className="ov-sub">当前驱动：{camProbe.primary.driver_label}</div>
                    {camProbe.primary.driver_is_temp && (
                      <div className="ov-sub">
                        当前插件：{!cam ? "尚未查询" : cam.plugin === "running" ? `运行中${camProbe.plugin_version ? `（${camProbe.plugin_version}）` : ""}` : cam.plugin === "not_deployed" ? "未安装插件" : "状态未知"}
                      </div>
                    )}
                  </>
                )}
                <button type="button" className="btn small" disabled={statusBusy} onClick={(e) => { e.stopPropagation(); void refreshCameraProbe(); void refreshCameraStatus(); }}>{statusBusy ? "查询中…" : "查询相机状态"}</button>
              </div>
            </section>

            <section className="card panel">
              <div className="panel-head">
                <h2>驱动与插件维护</h2>
                <span className="panel-note">恢复驱动后相机回到原厂 USB 驱动；卸载插件仅卸载相机内存中的拓展插件（无需重启相机）</span>
              </div>
              <div className="actions" style={{ marginBottom: 0 }}>
                <button type="button" className="btn" disabled={running} onClick={() => run("restore_driver", "恢复驱动", { confirmText: "即将卸载临时驱动并恢复 Windows 原生 USBSTOR 驱动。是否继续？" })}>恢复驱动</button>
                <button type="button" className="btn" disabled={running} onClick={() => run("quit_plugin", "卸载插件", { confirmText: "即将安全卸载相机内存中的拓展插件（无需重启相机）。是否继续？" })}>卸载插件</button>
              </div>
            </section>

            <section className="card panel">
              <div className="panel-head">
                <h2>一键注入拓展菜单</h2>
                <span className="panel-note">最近结果：{lastResult}</span>
              </div>
              <button
                type="button"
                className="btn primary big"
                disabled={running || !envCriticalOk || !cameraConnected}
                onClick={() => startInject()}
              >
                {running ? "注入进行中，请勿断开数据线…" : !cameraConnected ? "请先连接相机" : "执行真机注入"}
              </button>
              <label className="check-row spaced">
                <input type="checkbox" checked={injectRestore} onChange={(e) => setInjectRestore(e.target.checked)} />
                <span>完成后还原驱动（不勾选时，执行前弹窗询问；不还原则保持临时驱动，方便查询状态）</span>
              </label>
              <p className="block-note">
                {!cameraConnected
                  ? "当前未检测到相机：请确认相机已开机、用直连数据线连接，并将 USB 模式设为「大容量存储」；连接后上方状态会自动更新为已连接。"
                  : !envItems
                    ? "正在检查电脑环境，检查完成后即可执行注入。"
                    : !envCriticalOk
                      ? "电脑环境尚未就绪，请先点击上方「重新检查」处理标红项目，全部通过后方可注入。"
                      : "点击「执行真机注入」后将弹出确认窗口，请在窗口中逐项确认相机状态、电量与连接方式，并选择是否在完成后还原驱动。"}
              </p>
              {stepsOpen ? (
                <>
                  <ol className="steps-v">
                    {STEPS.map((name, i) => (
                      <li key={name} className={`step-v ${steps[i]}`}>
                        <span className="step-index">{steps[i] === "done" ? "✓" : steps[i] === "error" ? "!" : i + 1}</span>
                        <span className="step-name">{name}</span>
                        {steps[i] === "active" && <span className="spinner" />}
                      </li>
                    ))}
                  </ol>
                  <button type="button" className="btn-text" onClick={() => setStepsOpen(false)}>收起步骤列表</button>
                </>
              ) : (
                <div className="step-current">
                  <span className={`step-index ${steps[currentStepIdx] === "done" ? "done-ic" : steps[currentStepIdx] === "error" ? "error-ic" : ""}`}>
                    {steps[currentStepIdx] === "done" ? "✓" : steps[currentStepIdx] === "error" ? "!" : currentStepIdx + 1}
                  </span>
                  <span>当前步骤：<b>{currentStepLabel}</b></span>
                  {steps[currentStepIdx] === "active" && <span className="spinner" />}
                  <button type="button" className="btn-text" onClick={() => setStepsOpen(true)}>展开全部步骤</button>
                </div>
              )}
              <p className="muted">注入进度 {injected} / {STEPS.length} 步。注入成功后将自动查询相机状态并验证结果；详细状态见「状态」页。</p>
            </section>

            <details className="card panel advanced">
              <summary>高级操作（固化 Beta）</summary>

              <div className="beta-box">
                <div className="beta-head">
                  <h3>固化入口安装 <span className="beta-tag">Beta</span></h3>
                  <span className="panel-note">写入相机闪存 · 高风险</span>
                </div>
                <p className="muted beta-risk">
                  固化安装将向相机闪存分区（/etc）写入预加载入口，启用开机预加载，并清零 /dev/nflasha5
                  头部 64 字节以禁用 WBI 休眠快启，使拓展菜单支持开机自动加载。默认内存注入不会修改闪存；
                  固化操作可能导致相机无法启动（变砖）、数据丢失或失去官方保修，且仅适用于 ILCE-7RM3 v3.10。
                  安装前将自动完成全盘备份与内存自检，自检失败将中止写入；如需恢复，可在下方「回滚固化入口」。
                  操作前请确保电量充足（建议 50% 以上），过程中请勿断电、断开 USB 或强制关机。
                </p>
                <label className="check-row">
                  <input type="checkbox" checked={persistAck} onChange={(e) => setPersistAck(e.target.checked)} />
                  <span>已完整阅读上述风险，理解可能导致变砖、数据丢失及保修失效，愿意自行承担后果。</span>
                </label>
                <label className="check-row spaced">
                  <input type="checkbox" checked={persistRestore} onChange={(e) => setPersistRestore(e.target.checked)} />
                  <span>完成后还原驱动（不勾选时，执行前弹窗询问）</span>
                </label>
                <div className="field-row persist-confirm-row">
                  <span className="muted">再次输入「确认固化」以完成授权：</span>
                  <input
                    className="input persist-input"
                    value={persistConfirm}
                    onChange={(e) => setPersistConfirm(e.target.value)}
                    placeholder="确认固化"
                    disabled={persistBusy}
                  />
                </div>
                <div className="actions beta-actions">
                  <button type="button" className="btn" disabled={persistBusy} onClick={() => persistentAction("check")}>
                    {persistBusy ? "处理中…" : "检查固化状态（只读）"}
                  </button>
                  <button type="button" className="btn" disabled={persistBusy} onClick={() => openSdCardFolder()}>
                    打开 SD 卡文件夹
                  </button>
                  <button type="button" className="btn danger" disabled={persistBusy || !persistReady} onClick={() => persistentAction("install")}>
                    执行固化安装
                  </button>
                  <button type="button" className="btn" disabled={persistBusy || !persistReady} onClick={() => persistentAction("restore")}>
                    回滚固化入口
                  </button>
                </div>
                <p className="muted beta-hint">
                  未完成双重授权时，写入操作按钮不可用。固化完成后请冷重启（拔插电池或关机重启），菜单将显示「一键注入」入口。也可随时点击「打开 SD 卡文件夹」，将其中所有文件复制到 SD 卡根目录。
                </p>
              </div>
            </details>
          </>
        )}

        {view === "lut" && (
          <>
            <section className="card panel">
              <div className="panel-head">
                <h2>滤镜功能状态</h2>
                <button type="button" className="btn small" disabled={statusBusy} onClick={() => refreshLutStatus()}>{statusBusy ? "查询中…" : "刷新状态"}</button>
              </div>
              <p className="muted" style={{ margin: 0, lineHeight: 1.7 }}>
                {!lut
                  ? "尚未查询。点击「刷新状态」可查看滤镜模块加载情况及滤镜包数量（程序将自动临时连接相机完成查询，约需 1–2 分钟，请勿断开数据线）。"
                  : `滤镜模块${lut.fl4_loaded ? "已加载" : "未加载"}，相机内共有 ${lut.packs ?? "—"} 个滤镜包，当前套用${lut.selected ? `编号 ${lut.selected}` : "未套用具体风格（原样输出）"}。`}
              </p>
            </section>

            <section className="card panel">
              <div className="panel-head">
                <h2>批量转换（整包打包）</h2>
                <button className="btn" disabled={lutBusy} onClick={scanLut}>重新扫描 lut_cubes/</button>
              </div>
              <p className="muted">
                请先将 `.cube` 文件放入仓库的 `lut_cubes/` 文件夹（可按 `std/`、`slog2/`、`slog3/`、`hlg/` 建立子目录分类），
                再执行转换。转换需要电脑已安装 `numpy` 组件（缺失时日志将提示安装命令）。
              </p>
              {cubes === null ? (
                <p className="muted">尚未扫描到文件。</p>
              ) : cubes.length === 0 ? (
                <p className="muted">`lut_cubes/` 里尚未有 `.cube` 文件 — 放好后点击「重新扫描」。</p>
              ) : (
                <ul className="env-list cube-list">
                  {cubes.map((c) => (
                    <li key={c.path}>
                      <span className="badge source">{SOURCE_LABELS[c.source] ?? c.source}</span>
                      <span className="env-name">{c.relative}</span>
                      <span className="env-detail">{fmtSize(c.size)} · 源空间 {c.source}</span>
                    </li>
                  ))}
                </ul>
              )}
              <div className="actions" style={{ marginTop: 16, marginBottom: 0 }}>
                <button className="btn primary" disabled={lutBusy || !cubes?.length} onClick={() => convertLut("batch")}>
                  打包全部生成 custom-cubes.zplook
                </button>
                <button className="btn ghost" disabled={lutBusy} onClick={() => convertLut("builtin")}>
                  重新生成内置 Log/HLG 还原包
                </button>
              </div>
            </section>

            <section className="card panel">
              <div className="panel-head"><h2>单个 `.cube` / 自选文件夹</h2></div>
              <div className="field-grid">
                <label className="field">
                  <span>单个 .cube 文件</span>
                  <div className="field-row">
                    <input className="input grow" readOnly placeholder="尚未选择" value={singleCube} />
                    <button className="btn" disabled={lutBusy} onClick={pickSingleCube}>选择文件</button>
                  </div>
                </label>
                <label className="field">
                  <span>源空间（留自动即可）</span>
                  <select className="input" value={singleSource} onChange={(e) => setSingleSource(e.target.value)}>
                    <option value="auto">自动识别（按文件名/文件夹）</option>
                    <option value="std">创意风格 std</option>
                    <option value="slog2">S-Log2</option>
                    <option value="slog3">S-Log3</option>
                    <option value="hlg">HLG</option>
                  </select>
                </label>
                <label className="field">
                  <span>显示名称（可选）</span>
                  <input className="input" placeholder="留空则用文件名" value={singleName} onChange={(e) => setSingleName(e.target.value)} />
                </label>
              </div>
              <div className="actions" style={{ marginTop: 14, marginBottom: 0 }}>
                <button className="btn primary" disabled={lutBusy || !singleCube}
                  onClick={() => convertLut("single", { cube_path: singleCube, source: singleSource, name: singleName || undefined })}>
                  转换这个 .cube
                </button>
              </div>

              <div className="field-grid" style={{ marginTop: 18 }}>
                <label className="field">
                  <span>自选文件夹（递归查找里面的 .cube）</span>
                  <div className="field-row">
                    <input className="input grow" readOnly placeholder="尚未选择" value={lutDirPath} />
                    <button className="btn" disabled={lutBusy} onClick={pickLutFolder}>选择文件夹</button>
                  </div>
                </label>
              </div>
              <div className="actions" style={{ marginTop: 14, marginBottom: 0 }}>
                <button className="btn" disabled={lutBusy || !lutDirPath} onClick={() => convertLut("dir", { dir: lutDirPath })}>
                  打包这个文件夹
                </button>
              </div>
            </section>

            {lutResult && (
              <div className={`result-box ${lutResult.error ? "err" : "ok"}`}>
                {lutResult.error ? (
                  <>
                    <div>转换失败：{lutResult.failure?.title ?? lutResult.error}（详细原因及处理建议见上方提示卡）</div>
                  </>
                ) : `完成：${lutResult.output_path}（${fmtSize(lutResult.output_size)}）`}
                {!lutResult.error && <div className="muted">请将生成的文件复制到 SD 卡的 `/LUT/` 目录，并在相机菜单中执行「刷新SD卡LUT包 → 切换 LUT 包」。</div>}
              </div>
            )}
          </>
        )}

        {view === "sfx" && (
          <>
            <section className="card panel">
              <div className="panel-head"><h2>选择音频文件（支持 MP3 / WAV）</h2></div>
              <div className="field-row">
                <input className="input grow" readOnly placeholder="尚未选择音频文件" value={sfxPath} />
                <button className="btn" disabled={sfxBusy} onClick={pickAudio}>选择 MP3 / WAV</button>
              </div>
              {sfxProbe && (
                <div className="kv-grid">
                  <div><span>格式</span><b>{sfxProbe.format ?? "—"}</b></div>
                  <div><span>采样率</span><b>{sfxProbe.sample_rate ? `${sfxProbe.sample_rate} Hz` : "—"}</b></div>
                  <div><span>声道</span><b>{sfxProbe.channels ?? "—"}</b></div>
                  <div><span>时长</span><b>{sfxProbe.duration_sec !== undefined ? `${sfxProbe.duration_sec} 秒` : "—"}</b></div>
                  <div><span>位深</span><b>{sfxProbe.bits ? `${sfxProbe.bits}-bit` : "—"}</b></div>
                  <div><span>解码器</span><b>{sfxProbe.format === "WAV" ? "内置（免装任何东西）" : sfxProbe.ffmpeg_available ? "FFmpeg" : "未找到 FFmpeg"}</b></div>
                </div>
              )}
              <p className="muted">
                WAV 文件由程序内部直接处理；MP3 文件需要电脑上安装有 FFmpeg（未找到时将提示）。输出格式固定为相机支持的规格：
                24 kHz、单声道、16-bit WAV。快门音建议时长在 0.65 秒以内，最长约 1.3 秒，超出部分将在相机端自动截断。
              </p>
            </section>

            <section className="card panel">
              <div className="panel-head"><h2>裁剪与音量</h2></div>
              <div className="field-grid">
                <label className="field">
                  <span>从第几秒开始（跳过开头静音）</span>
                  <input className="input" inputMode="decimal" value={sfxStart} onChange={(e) => setSfxStart(e.target.value)} />
                </label>
                <label className="field">
                  <span>保留时长（秒，默认 0.65，最长 1.30）</span>
                  <input className="input" inputMode="decimal" value={sfxDuration} onChange={(e) => setSfxDuration(e.target.value)} />
                </label>
                <label className="field">
                  <span>音量增益（dB，0 为不变）</span>
                  <input className="input" inputMode="decimal" value={sfxGain} onChange={(e) => setSfxGain(e.target.value)} />
                </label>
                <label className="field">
                  <span>自动归一化峰值</span>
                  <select className="input" value={sfxNormalize ? "on" : "off"} onChange={(e) => setSfxNormalize(e.target.value === "on")}>
                    <option value="on">开（声音太小自动放大到合适音量）</option>
                    <option value="off">关（保持原音量，只做增益）</option>
                  </select>
                </label>
                <label className="field wide">
                  <span>输出文件夹（留空 = 仓库 `build/shutter_sfx/`）</span>
                  <div className="field-row">
                    <input className="input grow" readOnly placeholder="使用默认输出目录" value={sfxOutDir} />
                    <button className="btn" disabled={sfxBusy} onClick={pickOutDir}>选择文件夹</button>
                    {sfxOutDir && <button className="btn ghost" disabled={sfxBusy} onClick={() => setSfxOutDir("")}>恢复默认</button>}
                  </div>
                </label>
              </div>
              <div className="actions" style={{ marginTop: 16, marginBottom: 0 }}>
                <button className="btn primary" disabled={sfxBusy || !sfxPath} onClick={convertSfx}>
                  {sfxBusy ? "转换中…" : "转换为相机支持的 WAV"}
                </button>
              </div>
            </section>

            {sfxResult && (
              <div className={`result-box ${sfxResult.error ? "err" : "ok"}`}>
                {sfxResult.error ? (
                  <>
                    <div>转换失败：{sfxResult.failure?.title ?? sfxResult.error}（详细原因及处理建议见上方提示卡）</div>
                  </>
                ) : (
                  <>
                    <div>完成：{sfxResult.output_path}</div>
                    <div className="muted">
                      规格：{sfxResult.sample_rate} Hz · {sfxResult.channels} 声道 · {sfxResult.bits}-bit ·
                      时长 {sfxResult.output_duration_sec} 秒 · 文件大小 {fmtSize(sfxResult.output_size)}
                      {sfxResult.truncated ? " · 已按设置时长裁剪" : ""}
                    </div>
                    <div className="muted">请将该 WAV 文件复制到存储卡根目录的 `SHUTTER_SFX/` 文件夹，并在相机「快门音效设置」中刷新列表、选择并试听。</div>
                  </>
                )}
              </div>
            )}
          </>
        )}

        {view === "receive" && (
          <>
            <section className="card panel">
              <div className="panel-head">
                <h2>照片接收（USB3 PC Remote 直连）</h2>
                <span className="row-actions">
                  <button type="button" className="btn small" disabled={ptpBusy} onClick={() => ptpInfoAction()}>检测相机</button>
                  {!ptpRunning ? (
                    <button type="button" className="btn small primary" disabled={ptpBusy} onClick={() => ptpStart()}>开始接收</button>
                  ) : (
                    <button type="button" className="btn small" disabled={ptpBusy} onClick={() => ptpStop()}>停止接收</button>
                  )}
                </span>
              </div>
              <p className="muted" style={{ marginTop: 0, lineHeight: 1.7 }}>
                前置条件：在相机上开启 PC Remote（PC 遥控），用 USB3 数据线直连电脑并保持开机。程序通过 PTP 实时接收连拍缓存中的 cRAW 原始文件，并可同时导出 ARW/DNG 与预览图；原图仍保留在相机卡上。接收运行期间请不要拔线，结束时点「停止接收」。
              </p>
              <div className="field-grid">
                <label className="field wide">
                  <span>接收文件夹（留空 = 应用目录下的 build\ptp_out）</span>
                  <div className="field-row">
                    <input className="input grow" readOnly placeholder="使用默认输出目录" value={ptpOutDir} />
                    <button type="button" className="btn" disabled={ptpBusy || ptpRunning} onClick={() => pickReceiveDir(setPtpOutDir)}>选择文件夹</button>
                    {ptpOutDir && <button type="button" className="btn ghost" disabled={ptpBusy || ptpRunning} onClick={() => setPtpOutDir("")}>恢复默认</button>}
                  </div>
                </label>
              </div>
              <div className="receive-checks">
                <label className="check-row"><input type="checkbox" checked={ptpArw} onChange={(e) => setPtpArw(e.target.checked)} /><span>同时导出 ARW</span></label>
                <label className="check-row"><input type="checkbox" checked={ptpDng} onChange={(e) => setPtpDng(e.target.checked)} /><span>同时导出 DNG</span></label>
                <label className="check-row"><input type="checkbox" checked={ptpPreview} onChange={(e) => setPtpPreview(e.target.checked)} /><span>同时导出预览图</span></label>
              </div>
              <div className="stat-tiles">
                <div className="stat-tile"><span>接收状态</span><b>{ptpRunning ? "运行中" : "未运行"}</b></div>
                <div className="stat-tile"><span>已接收张数</span><b>{ptpStatus?.stats?.count ?? 0}</b></div>
                <div className="stat-tile"><span>数据总量</span><b>{fmtBytes(ptpStatus?.stats?.bytes)}</b></div>
                <div className="stat-tile"><span>最近速度</span><b>{ptpStatus?.stats?.last_speed != null ? `${ptpStatus.stats.last_speed} MB/s` : "—"}</b></div>
                <div className="stat-tile"><span>平均速度</span><b>{ptpStatus?.stats?.avg_speed != null ? `${ptpStatus.stats.avg_speed} MB/s` : "—"}</b></div>
              </div>
              <div className="hero-actions">
                <button type="button" className="btn" disabled={ptpBusy} onClick={() => openReceiveFolder(ptpOutDir || "build/ptp_out", "接收文件夹")}>打开接收目录</button>
              </div>
              {ptpInfo?.output_tail && (
                <div className="result-box" style={{ marginTop: 12 }}>
                  <pre className="mini-log">{ptpInfo.output_tail}</pre>
                </div>
              )}
            </section>

            <section className="card panel">
              <div className="panel-head">
                <h2>FTP 接收服务器（内置）</h2>
                <span className="row-actions">
                  {!ftpRunning ? (
                    <button type="button" className="btn small primary" disabled={ftpBusy} onClick={() => ftpStart()}>启动服务器</button>
                  ) : (
                    <button type="button" className="btn small" disabled={ftpBusy} onClick={() => ftpStop()}>停止服务器</button>
                  )}
                </span>
              </div>
              <p className="muted" style={{ marginTop: 0, lineHeight: 1.7 }}>
                相机端在 Tab 7 开启「后台FTP上传」后，会把新拍的 .ARW 经 Wi-Fi 自动传到此处（原图保留在相机卡上，不删除）。使用顺序：先在本页启动服务器 → 点「生成 FTP.CFG」写入应用的 sd_card 文件夹 → 将 sd_card 内所有文件复制到 SD 卡根目录 → 相机与本机连接同一局域网后启用上传。配置中的 host 为本机局域网地址，port/用户名/密码/子目录须与此处一致。
              </p>
              <div className="field-grid">
                <label className="field">
                  <span>监听端口</span>
                  <input className="input" inputMode="numeric" value={ftpPort} onChange={(e) => setFtpPort(e.target.value.replace(/[^0-9]/g, ""))} disabled={ftpRunning} />
                </label>
                <label className="field">
                  <span>用户名</span>
                  <input className="input" value={ftpUser} onChange={(e) => setFtpUser(e.target.value)} disabled={ftpRunning} />
                </label>
                <label className="field">
                  <span>密码</span>
                  <input className="input" value={ftpPass} onChange={(e) => setFtpPass(e.target.value)} disabled={ftpRunning} />
                </label>
                <label className="field">
                  <span>Wi-Fi 名称 SSID（可选）</span>
                  <input className="input" value={ftpSsid} onChange={(e) => setFtpSsid(e.target.value)} placeholder="留空 = 相机手动联网" />
                </label>
                <label className="field">
                  <span>Wi-Fi 密码 PSK（可选）</span>
                  <input className="input" value={ftpPsk} onChange={(e) => setFtpPsk(e.target.value)} placeholder="留空 = 相机手动联网" />
                </label>
                <label className="field wide">
                  <span>接收文件夹（留空 = 应用目录下的 build\ftp_uploads）</span>
                  <div className="field-row">
                    <input className="input grow" readOnly placeholder="使用默认接收目录" value={ftpDir} />
                    <button type="button" className="btn" disabled={ftpBusy || ftpRunning} onClick={() => pickReceiveDir(setFtpDir)}>选择文件夹</button>
                    {ftpDir && <button type="button" className="btn ghost" disabled={ftpBusy || ftpRunning} onClick={() => setFtpDir("")}>恢复默认</button>}
                  </div>
                </label>
              </div>
              <div className="stat-tiles">
                <div className="stat-tile"><span>服务器状态</span><b>{ftpRunning ? `运行中 ${ftpLanIp || "本机IP"}:${ftpPort || "2121"}` : "未启动"}</b></div>
                <div className="stat-tile"><span>已接收文件</span><b>{ftpStatus?.stats?.count ?? 0}</b></div>
                <div className="stat-tile"><span>数据总量</span><b>{fmtBytes(ftpStatus?.stats?.bytes)}</b></div>
                <div className="stat-tile"><span>平均速率</span><b>{ftpStatus?.stats?.avg_speed != null ? `${ftpStatus.stats.avg_speed} MB/s` : "—"}</b></div>
              </div>
              <p className="muted" style={{ marginTop: 8, marginBottom: 0 }}>
                相机上传子目录为 /a7r3_uploads（与生成的 FTP.CFG 中 dir 一致）。
              </p>
              <div className="hero-actions">
                <button type="button" className="btn" disabled={ftpBusy} onClick={() => ftpGenConfig()}>生成 FTP.CFG 到 sd_card 文件夹</button>
                <button type="button" className="btn" disabled={ftpBusy} onClick={() => openReceiveFolder(ftpDir || "build/ftp_uploads", "保存目录")}>打开保存目录</button>
                <button type="button" className="btn ghost" disabled={sfxBusy || lutBusy} onClick={() => openSdCardFolder()}>打开 SD 卡文件夹</button>
              </div>
            </section>
          </>
        )}

        {view === "status" && (
          <>
            <section className="card panel" id="status-camera">
              <div className="panel-head">
                <h2>相机状态</h2>
                <button type="button" className="btn small" disabled={statusBusy} onClick={() => refreshCameraStatus()}>{statusBusy ? "查询中…" : "刷新相机状态"}</button>
              </div>
              <div className={`hero-status ${camHero.mod}`}>
                <h2>{camHero.title}</h2>
                <p>{camHero.desc}</p>
              </div>
              <p className="muted" style={{ marginTop: 10 }}>
                查询时程序将自动：加载临时驱动 → 进入服务模式 → 读取状态 → 恢复原厂驱动。首次查询约需 1–2 分钟（后续可能更快），期间请保持数据线连接，勿操作相机；查询结束后相机恢复普通存储模式为正常现象。
              </p>
              <section className="cards cards-4">
                <div className="card stat">
                  <div className="card-label">相机型号</div>
                  <div className="card-value small">{cam?.model ?? "—"}</div>
                  <div className="card-note">你连着的这台相机</div>
                </div>
                <div className="card stat">
                  <div className="card-label">系统版本</div>
                  <div className="card-value small">{cam?.build ?? "—"}</div>
                  <div className="card-note">相机固件的版本号</div>
                </div>
                <div className="card stat">
                  <div className="card-label">主程序运行状态</div>
                  <div className="card-value small">{camPluginText}</div>
                  <div className="card-note">{cam?.connected || !cam ? "拓展插件在相机内的运行情况" : "请先连接相机后查看此项"}</div>
                </div>
                <div className="card stat">
                  <div className="card-label">已读回的设置数量</div>
                  <div className="card-value small">{cam && typeof cam.config_applied === "number" ? `${cam.config_applied} 项` : "—"}</div>
                  <div className="card-note">插件读回的相机设置项数量</div>
                </div>
              </section>
              <div className="panel-head" style={{ marginTop: 16 }}>
                <h2>各项功能清单</h2>
                <span className="panel-note">标记「正常」表示功能已就绪；「未就绪」表示尚未生效</span>
              </div>
              {!cam ? (
                <p className="muted">尚未获取数据。点击上方「刷新相机状态」后，此处将逐项显示各功能状态。</p>
              ) : (
                <div className="hook-grid">
                  {camHookEntries.map(([key, info]) => {
                    const on = !!camHooks[key];
                    return (
                      <div key={key} className={`hook-tile ${on ? "" : "idle"}`}>
                        <div className="hook-head">
                          <span className="hook-name">{info.label}</span>
                          <span className={`badge ${on ? "ok" : "idle"}`}>{on ? "✓ 正常" : "未就绪"}</span>
                        </div>
                        <div className="hook-desc">{info.desc}</div>
                      </div>
                    );
                  })}
                </div>
              )}
            </section>

            <section className="card panel" id="status-lut">
              <div className="panel-head">
                <h2>滤镜状态</h2>
                <span className="row-actions">
                  <button type="button" className="btn small" disabled={statusBusy} onClick={() => refreshLutStatus()}>{statusBusy ? "查询中…" : "刷新滤镜状态"}</button>
                  <button type="button" className="btn small ghost" onClick={() => goto("lut")}>去转换滤镜</button>
                </span>
              </div>
              <p className="muted" style={{ marginTop: 0, lineHeight: 1.7 }}>
                {!lut
                  ? "尚未查询。点击「刷新滤镜状态」可查看滤镜模块加载情况及滤镜包数量（程序将自动临时连接相机完成查询，约需 1–2 分钟，请勿断开数据线）。"
                  : `滤镜模块${lut.fl4_loaded ? "已加载" : "未加载"}${lut.ready ? "，现已可套用滤镜" : "，暂未就绪（请确认插件已安装）"}。`}
              </p>
              <ul className="status-list">
                <li>
                  <span>滤镜模块</span>
                  <span className="status-note"><span className={`badge ${lut?.fl4_loaded ? "ok" : "idle"}`}>{!lut ? "尚未查询" : lut.fl4_loaded ? "已加载" : "未加载"}</span></span>
                </li>
                <li>
                  <span>滤镜包数量</span>
                  <span className="status-note">{lut && lut.packs !== undefined && lut.packs !== null ? `${lut.packs} 个` : "—"}</span>
                </li>
                <li>
                  <span>当前套用的滤镜</span>
                  <span className="status-note">{!lut ? "—" : lut.selected ? `编号 ${lut.selected}` : "未套用（原样输出）"}</span>
                </li>
                {lutIndicators.map((it) => (
                  <li key={it.key}>
                    <span>{it.label}</span>
                    <span className="status-note"><span className={`badge ${it.on ? "ok" : "idle"}`}>{it.on ? "开" : "关"}</span></span>
                  </li>
                ))}
                {lut && (
                  <li>
                    <span>接口版本</span>
                    <span className="status-note">{lutAbiText}{lut.abi === 1 ? "（建议用新版）" : ""}</span>
                  </li>
                )}
              </ul>
            </section>

            <section className="card panel" id="status-env">
              <div className="panel-head">
                <h2>电脑环境检查</h2>
                <button type="button" className="btn small" disabled={running} onClick={() => checkEnv()}>重新检查环境</button>
              </div>
              <div className={`hero-status ${!envItems ? "idle" : envCriticalOk ? "ok" : "bad"}`}>
                <h2>
                  {!envItems
                    ? "尚未检查环境"
                    : envCriticalOk
                      ? "环境正常，可以执行真机注入"
                      : "组件缺失，请先处理标红项目"}
                </h2>
                <p>
                  {!envItems
                    ? "点击「重新检查环境」，逐项确认电脑上的必备组件是否齐全。"
                    : envCriticalOk
                      ? `关键组件共 ${envCritical.length} 项均已就绪。连接相机并确认电量充足后，即可前往「一键注入」页执行注入。`
                      : "关键组件尚未齐备，直接注入可能失败。请先处理下方标红的「需处理」项目，再重新检查。"}
                </p>
              </div>
              <div className="panel-head" style={{ marginTop: 16 }}>
                <h2>逐项检查清单</h2>
                {envItems && <span className="panel-note">{envOkCount} / {envTotal} 项就绪</span>}
              </div>
              {!envItems ? (
                <p className="muted">尚未检查。点击上方「重新检查环境」将逐项显示检查结果。</p>
              ) : (
                <ul className="status-list">
                  {envItems.map((item) => {
                    const info = ENV_INFO[item.name];
                    const label = info?.label ?? item.name;
                    const detail = item.ok ? (info?.okDetail ?? item.detail) : (info?.badDetail ?? item.detail);
                    return (
                      <li key={item.name}>
                        <span className={`badge ${item.ok ? "ok" : "bad"}`}>{item.ok ? "就绪" : "需处理"}</span>
                        <span>
                          <span className="env-name">{label}</span>
                          {info && <span className="status-sub">文件：{item.name}</span>}
                        </span>
                        <span className="env-detail">{detail}</span>
                      </li>
                    );
                  })}
                </ul>
              )}
            </section>

          </>
        )}

        {view === "update" && (
          <>
            <section className="card panel">
              <div className="panel-head">
                <h2>注入文件更新（自 GitHub 获取最新版本）</h2>
                <span className="row-actions">
                  <button type="button" className="btn small" disabled={updateBusy} onClick={() => checkUpdate(true)}>{updateBusy ? "处理中…" : "检查更新"}</button>
                  <button type="button" className="btn small primary" disabled={updateBusy || !updateAvailable} onClick={() => applyUpdate()}>下载更新</button>
                </span>
              </div>
              {!updateInfo ? (
                <p className="muted" style={{ margin: 0, lineHeight: 1.7 }}>
                  尚未检查。点击「检查更新」后，程序将访问 GitHub 比对注入文件（插件本体、滤镜核心模块、注入脚本）是否为最新版本，无需重新安装应用。
                </p>
              ) : updateInfo.exit_code === 1 ? (
                <p className="muted" style={{ margin: 0, lineHeight: 1.7 }}>
                  上次检查未能连接 GitHub（多为网络问题）。请点击「检查更新」重试；当前版本仍可正常注入，不受影响。
                </p>
              ) : updateInfo.up_to_date ? (
                <p className="muted" style={{ margin: 0, lineHeight: 1.7 }}>
                  当前已是最新版本（GitHub 提交 {updateInfo.latest_sha}{updateInfo.latest_date ? `，${fmtDate(String(updateInfo.latest_date))}` : ""}）。
                  {updateInfo.latest_message ? `最新提交说明：${updateInfo.latest_message}` : ""}
                </p>
              ) : (
                <>
                  <p className="muted" style={{ marginTop: 0, lineHeight: 1.7 }}>
                    发现可更新的版本：共 {updateChanged.length} 个文件、{fmtSize(updateInfo.total_size)}（GitHub 提交 {updateInfo.latest_sha}）。
                    点击「下载更新」后将先完成全部下载与校验，再统一替换；失败时自动恢复旧版本。
                  </p>
                  <ul className="status-list">
                    {updateChanged.map((c: any) => (
                      <li key={c.path}>
                        <span>{UPDATE_LABELS[c.path] ?? c.path}</span>
                        <span className="status-note">{fmtSize(c.size)}</span>
                      </li>
                    ))}
                  </ul>
                </>
              )}
              <p className="muted" style={{ marginBottom: 0, marginTop: 10 }}>
                说明：更新仅替换注入文件，应用界面保持不变；替换前旧文件将自动备份。若后续版本更新了界面功能，需重新下载安装包覆盖安装。
              </p>
            </section>
          </>
        )}
        {view === "manual" && (
          <>
            <section className="manual-alert" role="alert">
              <h2>重要提示：程序提示出现前，请不要拔线</h2>
              <p>不论操作成功或失败，程序都会给出明确提示。在程序提示出现之前，请勿拔下数据线或关闭相机；否则可能造成连接中断或文件损坏，因此引发的问题由操作者自行承担。</p>
              <p>操作途中相机可能显示「请检查所连接的设备」，此为正常情况，请不要拔线，正常等待流程走完。</p>
            </section>

            <section className="card panel manual-sec">
              <h2>一、首次使用准备（按顺序执行）</h2>
              <ol className="manual-steps">
                <li><span><b>安装应用</b>：运行安装包完成安装，启动后允许管理员权限提示；顶部状态应显示「运行正常」。</span></li>
                <li><span><b>确认机型与固件</b>：本工具仅适用于 Sony ILCE-7RM3、系统固件 v3.10，其他机型请勿使用。</span></li>
                <li><span><b>设置相机 USB 模式</b>：在相机上打开 MENU → 设置 → USB连接，设为「大容量存储 (Mass Storage)」。</span></li>
                <li><span><b>连接相机</b>：相机开机，用支持数据传输的 USB 线直连电脑（不要经过扩展坞），电量建议 50% 以上。</span></li>
              </ol>
            </section>

            <section className="card panel manual-sec">
              <h2>二、一键注入（内存注入，日常推荐方式）</h2>
              <ol className="manual-steps">
                <li><span><b>查看环境卡</b>：打开「一键注入」页，确认「电脑环境」为✓ 必备组件完整；若为✗，点「重新检查」处理标红项。</span></li>
                <li><span><b>选择是否恢复驱动</b>：勾选「完成后还原驱动」则注入结束自动恢复原厂驱动；不勾选时点击注入会弹窗询问，选「不还原」可保持临时驱动方便随后查询状态。</span></li>
                <li><span><b>执行注入</b>：点击「执行真机注入」并确认弹窗；过程中保持相机开机、数据线连接稳定，不要操作相机开关与菜单。</span></li>
                <li><span><b>等待七步完成</b>：步骤条实时显示进度；途中相机显示「请检查所连接的设备」属正常现象，请勿拔线，正常等待流程走完；任一步变红即为失败步骤，顶部红色卡片会给出原因与处理建议，点「重新尝试」即可重试。</span></li>
                <li><span><b>查看验证结果</b>：注入成功后应用自动查询状态，下方「注入结果验证」区显示插件运行状态与各项功能清单；全部正常即可在相机菜单第 7 页使用拓展功能（关机重启后需重新注入）。具体功能项以相机当前插件版本菜单为准（可能包含曝光模拟、白平衡增强、PC Remote 直出等扩展功能）。</span></li>
                <li><span><b>恢复驱动（如选择不自动恢复）</b>：全部使用完毕后，在「高级操作」区点「恢复驱动」，电脑将换回原厂驱动，相机可正常作为存储设备使用；也可在「状态」页查看详细状态。</span></li>
              </ol>
            </section>

            <section className="card panel manual-sec">
              <h2>三、滤镜 LUT 转换</h2>
              <ol className="manual-steps">
                <li><span><b>准备 .cube 文件</b>：单个文件可在页面选择；批量转换请将文件放入应用目录的 `lut_cubes\` 文件夹（可按 std/slog2/slog3/hlg 建子目录）。</span></li>
                <li><span><b>执行转换</b>：点「打包全部」或「转换这个 .cube」，生成 .zplook 文件（缺 numpy 时日志会提示安装命令）。</span></li>
                <li><span><b>复制到存储卡</b>：将生成文件复制到 SD 卡的 `/LUT/` 目录。</span></li>
                <li><span><b>相机内启用</b>：在相机菜单执行「刷新SD卡LUT包 → 切换 LUT 包」选择包编号；当前套用状态可在「滤镜 LUT」页顶部查看。</span></li>
              </ol>
            </section>

            <section className="card panel manual-sec">
              <h2>四、快门声音转换</h2>
              <ol className="manual-steps">
                <li><span><b>选择音频</b>：点「选择 MP3 / WAV」，应用自动读取格式、时长等信息；MP3 需要电脑安装 FFmpeg，WAV 可直接处理。</span></li>
                <li><span><b>设置裁剪</b>：按需填写起始秒、时长（建议 0.65 秒，最长约 1.3 秒）、增益与归一化。</span></li>
                <li><span><b>执行转换</b>：点「转换为相机支持的 WAV」，生成 24 kHz 单声道 16-bit 音频。</span></li>
                <li><span><b>复制到存储卡并试听</b>：将文件复制到存储卡根目录的 `SHUTTER_SFX\`，在相机「快门音效设置」中刷新列表、选择并试听。</span></li>
              </ol>
            </section>

            <section className="card panel manual-sec">
              <h2>五、照片接收（USB3 直连与 FTP 上传）</h2>
              <ol className="manual-steps">
                <li><span><b>USB3 直连接收</b>：在相机上开启 PC Remote（PC 遥控），用 USB3 数据线直连电脑；在「照片接收」页点「检测相机」，确认识别到设备（054C:0C33）。</span></li>
                <li><span><b>开始接收</b>：选择接收文件夹，按需勾选同时导出 ARW/DNG/预览图，点「开始接收」；用需要连拍的方式拍照，文件会实时拉取到所选文件夹，页面顶部实时显示已接收张数、数据总量与最近/平均速度，结束时点「停止接收」；点「打开接收目录」可直接查看已接收文件。此模式要求相机持续连接，请不要中途拔线。</span></li>
                <li><span><b>启动 FTP 服务器</b>：在「照片接收」页设置端口（默认 2121）、接收文件夹与账号，点「启动服务器」；页面会显示本机局域网地址。</span></li>
                <li><span><b>生成并部署 FTP.CFG</b>：按需填写可选的 Wi-Fi 名称（SSID）与密码（PSK，留空则由相机手动联网），点「生成 FTP.CFG 到 sd_card 文件夹」，再点「打开 SD 卡文件夹」，将其中所有文件复制到 SD 卡根目录（配置文件位于 A7R3EXT\FTP.CFG，host 请确认与本机局域网地址一致）；接收中页面会显示已接收文件数与总量，点「打开保存目录」可直接查看文件。</span></li>
                <li><span><b>相机端上传</b>：将相机连上与电脑同一局域网（Wi-Fi），在 Tab 7 开启「后台FTP上传」；新拍的 .ARW 会自动传到接收文件夹的 a7r3_uploads 子目录，原图仍保留在相机卡上、不删除。</span></li>
              </ol>
            </section>

            <section className="card panel manual-sec">
              <h2>六、固化入口（Beta，高风险）</h2>
              <ol className="manual-list">
                <li><b>保持连接等待自动切换</b>：程序会自动临时切换驱动并把相机切入服务模式；若相机当前为大容量存储模式，请保持开机与数据线连接等待，不要中途拔线或反复插拔。</li>
                <li><b>先确认必要性</b>：固化会把开机入口写入闪存，之后开机自动加载（仍需 SD 卡上的插件文件）。常规使用推荐内存注入。</li>
                <li><b>只读检查</b>：在「一键注入」页展开「高级操作」，先点「检查固化状态（只读）」查看相机现状。</li>
                <li><b>双重授权</b>：阅读全部风险提示后勾选确认框，并输入「确认固化」；再按需勾选「完成后还原驱动」（不勾选时弹窗询问）。</li>
                <li><b>执行安装</b>：点「执行固化安装」并确认写入清单；程序先全盘备份并做内存自检，自检失败零写入中止。</li>
                <li><b>冷重启生效</b>：安装完成后彻底冷重启（拔插电池或关机重启），菜单第 7 页将显示「一键注入」。</li>
                <li><b>拷贝卡文件</b>：安装成功会弹窗询问打开 sd_card 文件夹（也可点独立按钮），将其中所有文件复制到 SD 卡根目录。</li>
                <li><b>回滚</b>：需要撤销时在同一面板完成双重授权后点「回滚固化入口」。</li>
              </ol>
            </section>

            <section className="card panel manual-sec">
              <h2>七、注入文件更新</h2>
              <ol className="manual-steps">
                <li><span><b>检查更新</b>：在「更新」页点「检查更新」，应用比对 GitHub 上的注入文件哈希（插件、滤镜模块、脚本与卡包）。</span></li>
                <li><span><b>下载更新</b>：有新版时点「下载更新」；程序先全部下载并校验、再统一替换，失败自动恢复旧版本。请保持联网，界面改版仍需重新下载安装包覆盖。</span></li>
              </ol>
            </section>

            <section className="card panel manual-sec">
              <h2>八、失败处理</h2>
              <ol className="manual-steps">
                <li><span><b>先看红色卡片</b>：标题为结论，处理建议为下一步操作；按建议处理后点「重新尝试」。</span></li>
                <li><span><b>再看日志</b>：点「查看详细日志」展开底部日志区，最近的错误在末尾；把日志完整复制反馈给开发者最有帮助。</span></li>
                <li><span><b>不要反复强行重试</b>：同一错误连续失败两次以上，请先按卡片建议逐项排查（连接、模式、电量、驱动恢复），仍不行再反馈日志。</span></li>
              </ol>
            </section>
          </>
        )}
        {logDrawer}
      </main>

      {confirmState && (
        <div className="notice-overlay" onClick={() => settleConfirm(0)}>
          <div className="notice-card confirm-card" role="alertdialog" aria-modal="true" onClick={(e) => e.stopPropagation()}>
            <p className="confirm-msg">{confirmState.message}</p>
            <div className="confirm-actions">
              {confirmState.buttons.map((label, i) => (
                <button
                  key={`${label}-${i}`}
                  type="button"
                  className={`btn ${i === confirmState.buttons.length - 1 ? "primary" : ""}`}
                  autoFocus={i === confirmState.buttons.length - 1}
                  onClick={() => settleConfirm(i)}
                >
                  {label}
                </button>
              ))}
            </div>
          </div>
        </div>
      )}

      {noticeOpen && (
        <div className="notice-overlay">
          <div className="notice-card" role="dialog" aria-modal="true" aria-labelledby="notice-title">
            <h2 id="notice-title">使用须知</h2>
            <p>本工具通过临时切换 USB 驱动并进入相机服务模式完成内存注入；固化功能（Beta）会向相机闪存写入开机入口。继续使用前请完整阅读以下事项：</p>
            <ul className="notice-list">
              <li>仅适用于 <b>Sony ILCE-7RM3、固件 v3.10</b>；请确认相机电量充足（建议 50% 以上），使用支持数据传输的 USB 线直连电脑，不要经扩展坞。</li>
              <li>相机 USB 连接模式须设为「<b>大容量存储</b>」；操作途中显示「请检查所连接的设备」为正常情况，不要拔线。</li>
              <li>不论成功或失败，程序都会给出明确提示；<b>在程序提示出现前不要拔线、断电或强制关机</b>，否则可能造成连接中断或文件损坏。</li>
              <li>内存注入不修改闪存，可随时重新注入；<b>固化操作会修改闪存分区</b>（含清零 nflasha5 头部 64 字节），可能导致相机无法启动、数据丢失或失去官方保修。固化前程序会自动全盘备份并自检，自检失败将中止写入；该功能仅在高级操作中以 Beta 形式提供，请谨慎决定。</li>
            </ul>
            <label className="check-row spaced">
              <input type="checkbox" checked={noticeAck} onChange={(e) => setNoticeAck(e.target.checked)} />
              <span>我已阅读并理解上述风险提示，愿意自行承担操作风险。</span>
            </label>
            <label className="check-row spaced">
              <input type="checkbox" checked={noticeNoShow} onChange={(e) => setNoticeNoShow(e.target.checked)} />
              <span>不再显示本提示</span>
            </label>
            <button
              type="button"
              className="btn primary big notice-btn"
              disabled={!noticeAck}
              onClick={() => {
                if (noticeNoShow) {
                  try { localStorage.setItem("a7r3_notice_dismissed", "1"); } catch { /* ignore */ }
                }
                setNoticeOpen(false);
                goto("manual");
              }}
            >
              打开操作手册
            </button>
            <p className="muted notice-foot">本提示不会在勾选风险确认前提供关闭入口；点击上方按钮进入操作手册即开始使用。</p>
          </div>
        </div>
      )}
    </div>
  );
}
