// Bo cai Man Doc 9:16 cho OBS. Bien dich bang csc.exe co san trong Windows (C# 5).
// Tham so: /S (im lang)  /uninstall  /D=<thu muc plugins> (chi dung khi thu nghiem)
using System;
using System.ComponentModel;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Reflection;
using System.Security.Principal;
using System.Windows.Forms;
using Microsoft.Win32;

[assembly: AssemblyTitle("Màn dọc 9:16 cho OBS Studio")]
[assembly: AssemblyProduct("Màn dọc 9:16")]
[assembly: AssemblyVersion("1.1.0.0")]
[assembly: AssemblyFileVersion("1.1.0.0")]

static class Program
{
    public const string Version = "1.1";
    const string Id = "man-doc-916";
    const string UninstallKey = @"Software\Microsoft\Windows\CurrentVersion\Uninstall\" + Id;
    static readonly Version MinObs = new Version(33, 0);

    static string pluginsRoot = Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.CommonApplicationData), @"obs-studio\plugins");
    static bool customRoot;

    static string Root { get { return Path.Combine(pluginsRoot, Id); } }
    static string BinDir { get { return Path.Combine(Root, @"bin\64bit"); } }
    static string Dll { get { return Path.Combine(BinDir, Id + ".dll"); } }
    static string Uninstaller { get { return Path.Combine(Root, "uninstall.exe"); } }
    public static bool Installed { get { return File.Exists(Dll); } }
    public static string Target { get { return Root; } }

    [STAThread]
    static int Main(string[] args)
    {
        bool silent = false, uninstall = false;
        foreach (string a in args)
        {
            if (a.Equals("/S", StringComparison.OrdinalIgnoreCase)) silent = true;
            else if (a.Equals("/uninstall", StringComparison.OrdinalIgnoreCase)) uninstall = true;
            else if (a.StartsWith("/D=", StringComparison.OrdinalIgnoreCase)) { pluginsRoot = Path.GetFullPath(a.Substring(3)); customRoot = true; }
        }
        if (silent)
        {
            try
            {
                if (uninstall) Uninstall(); else Install();
                return 0;
            }
            catch (Exception) { return 1; }
        }
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        Application.Run(new MainForm(uninstall));
        return 0;
    }

    public static bool ObsRunning()
    {
        Process[] found = Process.GetProcessesByName("obs64");
        foreach (Process p in found) p.Dispose();
        return found.Length > 0;
    }

    /// Duong dan obs64.exe, null neu khong tim thay
    public static string FindObs()
    {
        foreach (RegistryView view in new[] { RegistryView.Registry64, RegistryView.Registry32 })
        {
            using (RegistryKey hklm = RegistryKey.OpenBaseKey(RegistryHive.LocalMachine, view))
            using (RegistryKey key = hklm.OpenSubKey(@"SOFTWARE\OBS Studio"))
            {
                string dir = key == null ? null : key.GetValue("") as string;
                if (string.IsNullOrEmpty(dir)) continue;
                string exe = Path.Combine(dir, @"bin\64bit\obs64.exe");
                if (File.Exists(exe)) return exe;
            }
        }
        string normal = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles),
            @"obs-studio\bin\64bit\obs64.exe");
        return File.Exists(normal) ? normal : null;
    }

    public static string DescribeObs(out bool ok)
    {
        ok = false;
        string exe = FindObs();
        if (exe == null) return "Không tìm thấy OBS Studio. Hãy cài OBS trước, rồi chạy lại bộ cài này.";
        FileVersionInfo v = FileVersionInfo.GetVersionInfo(exe);
        Version found = new Version(v.FileMajorPart, v.FileMinorPart);
        if (found < MinObs)
            return "Đang có OBS " + found + ". Plugin cần OBS " + MinObs + " trở lên, hãy cập nhật OBS trước.";
        ok = true;
        return "Đã tìm thấy OBS Studio " + v.ProductVersion;
    }

    static bool IsAdmin()
    {
        using (WindowsIdentity id = WindowsIdentity.GetCurrent())
            return new WindowsPrincipal(id).IsInRole(WindowsBuiltInRole.Administrator);
    }

    /// Go file plugin cu ra khoi cho. OBS dang mo thi Windows khong cho xoa DLL nhung van cho doi ten / doi cho:
    /// OBS chay tiep voi ban cu toi khi khoi dong lai. Tra ve cho moi cua file, null neu da xoa han.
    static string Park(string file)
    {
        foreach (string place in new[] { Path.GetDirectoryName(file), Path.GetTempPath() })
            foreach (string left in Directory.GetFiles(place, Path.GetFileName(file) + ".*.old"))
                try { File.Delete(left); } catch (IOException) { } catch (UnauthorizedAccessException) { }
        if (!File.Exists(file)) return null;
        try { File.Delete(file); return null; }
        catch (IOException) { }
        catch (UnauthorizedAccessException) { }
        string name = "." + Guid.NewGuid().ToString("N").Substring(0, 8) + ".old", temp = Path.GetTempPath();
        if (string.Equals(Path.GetPathRoot(Path.GetFullPath(temp)), Path.GetPathRoot(Path.GetFullPath(file)), StringComparison.OrdinalIgnoreCase))
        {
            // cung o dia: dua vao thu muc tam, lan cai sau se xoa
            string away = Path.Combine(temp, Path.GetFileName(file) + name);
            try { File.Move(file, away); return away; }
            catch (IOException) { }
            catch (UnauthorizedAccessException) { }
        }
        File.Move(file, file + name); // khong co duoi .dll nen OBS khong nap; lan cai sau se xoa
        return file + name;
    }

    public static void Install()
    {
        Directory.CreateDirectory(BinDir);
        Directory.CreateDirectory(Path.Combine(Root, "data"));

        // Ghi ra file tam roi moi thay, de loi giua chung khong lam hong ban dang dung
        string temp = Dll + ".new";
        using (Stream src = Assembly.GetExecutingAssembly().GetManifestResourceStream("plugin.dll"))
        using (FileStream dst = File.Create(temp))
            src.CopyTo(dst);
        string old = Park(Dll);
        try { File.Move(temp, Dll); }
        catch (Exception)
        {
            if (old != null) File.Move(old, Dll);
            throw;
        }

        string self = Assembly.GetExecutingAssembly().Location;
        if (!string.Equals(self, Uninstaller, StringComparison.OrdinalIgnoreCase)) File.Copy(self, Uninstaller, true);
        if (customRoot) return;

        RegistryKey hive = IsAdmin() ? Registry.LocalMachine : Registry.CurrentUser;
        using (RegistryKey key = hive.CreateSubKey(UninstallKey))
        {
            key.SetValue("DisplayName", "Màn dọc 9:16 (plugin OBS)");
            key.SetValue("DisplayVersion", Version);
            key.SetValue("DisplayIcon", Uninstaller);
            key.SetValue("InstallLocation", Root);
            key.SetValue("UninstallString", "\"" + Uninstaller + "\" /uninstall");
            key.SetValue("QuietUninstallString", "\"" + Uninstaller + "\" /uninstall /S");
            key.SetValue("EstimatedSize", (int)(new FileInfo(Dll).Length / 1024), RegistryValueKind.DWord);
            key.SetValue("NoModify", 1, RegistryValueKind.DWord);
            key.SetValue("NoRepair", 1, RegistryValueKind.DWord);
        }
    }

    public static void Uninstall()
    {
        if (File.Exists(Dll)) Park(Dll);
        if (!customRoot)
        {
            Registry.CurrentUser.DeleteSubKeyTree(UninstallKey, false);
            if (IsAdmin()) Registry.LocalMachine.DeleteSubKeyTree(UninstallKey, false);
        }
        RemoveIfEmpty(BinDir);
        RemoveIfEmpty(Path.Combine(Root, "bin"));
        RemoveIfEmpty(Path.Combine(Root, "data"));

        string self = Assembly.GetExecutingAssembly().Location;
        if (!string.Equals(self, Uninstaller, StringComparison.OrdinalIgnoreCase))
        {
            if (File.Exists(Uninstaller)) File.Delete(Uninstaller);
            RemoveIfEmpty(Root);
            return;
        }
        // Chuong trinh khong tu xoa duoc chinh no khi dang chay: nho cmd xoa sau vai giay.
        // rmdir khong co /s nen chi xoa duoc thu muc rong.
        ProcessStartInfo psi = new ProcessStartInfo("cmd.exe",
            "/c ping -n 3 127.0.0.1 >nul & del \"" + Uninstaller + "\" & rmdir \"" + Root + "\"");
        psi.CreateNoWindow = true;
        psi.UseShellExecute = false;
        psi.WorkingDirectory = Path.GetTempPath();
        Process.Start(psi).Dispose();
    }

    static void RemoveIfEmpty(string dir)
    {
        if (Directory.Exists(dir) && Directory.GetFileSystemEntries(dir).Length == 0) Directory.Delete(dir);
    }

    /// Chay viec can lam; neu Windows tu choi quyen ghi thi hoi quyen quan tri roi lam lai.
    public static void Run(bool uninstall)
    {
        try
        {
            if (uninstall) Uninstall(); else Install();
        }
        catch (UnauthorizedAccessException)
        {
            if (IsAdmin()) throw;
            ProcessStartInfo psi = new ProcessStartInfo(Assembly.GetExecutingAssembly().Location,
                "/S" + (uninstall ? " /uninstall" : ""));
            psi.Verb = "runas";
            psi.UseShellExecute = true;
            using (Process p = Process.Start(psi))
            {
                p.WaitForExit();
                if (p.ExitCode != 0) throw new IOException("Không ghi được vào " + Root);
            }
        }
    }
}

class MainForm : Form
{
    readonly Label status = new Label();
    readonly Button main = new Button();
    readonly Button second = new Button();
    bool finished;

    static readonly Color Back = Color.FromArgb(29, 31, 38), Panel = Color.FromArgb(39, 42, 51),
        Accent = Color.FromArgb(40, 76, 184), Text1 = Color.White, Text2 = Color.FromArgb(190, 194, 205);

    public MainForm(bool uninstallMode)
    {
        AutoScaleDimensions = new SizeF(96, 96);
        AutoScaleMode = AutoScaleMode.Dpi;
        ClientSize = new Size(560, 400);
        FormBorderStyle = FormBorderStyle.FixedSingle;
        MaximizeBox = false;
        StartPosition = FormStartPosition.CenterScreen;
        BackColor = Back;
        ForeColor = Text1;
        Font = new Font("Segoe UI", 10f);
        Text = "Cài đặt Màn dọc 9:16";
        try { Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath); } catch (Exception) { }

        Controls.Add(MakeLabel("Màn dọc 9:16", 28, 22, 500, 38, new Font("Segoe UI Semibold", 18f), Text1));
        Controls.Add(MakeLabel("Plugin OBS Studio, phiên bản " + Program.Version, 30, 62, 500, 24, Font, Text2));

        Label about = MakeLabel(
            "•  Thêm một màn hình dọc ngay trong OBS, luôn đúng tỷ lệ 9:16\n" +
            "•  Tạo nguồn mới hoặc lấy từ màn chính sang, kéo thả để dàn cảnh\n" +
            "•  Ghi hình riêng ra file dọc\n" +
            "•  Đưa màn dọc ra camera ảo của OBS", 0, 0, 500, 112, Font, Text1);
        about.Padding = new Padding(16, 12, 16, 8);
        about.BackColor = Panel;
        about.Location = new Point(30, 100);
        Controls.Add(about);

        status.SetBounds(30, 226, 500, 100);
        status.ForeColor = Text2;
        Controls.Add(status);

        Style(main, 380, 340, Accent);
        Style(second, 220, 340, Panel);
        main.Click += OnMain;
        second.Click += OnSecond;
        AcceptButton = main;
        Controls.Add(main);
        Controls.Add(second);

        bool ok;
        string obs = Program.DescribeObs(out ok);
        if (uninstallMode)
        {
            Text = "Gỡ Màn dọc 9:16";
            main.Text = "Gỡ cài đặt";
            second.Text = "Hủy";
            status.Text = "Plugin sẽ được gỡ khỏi OBS. Scene, nguồn và video đã ghi của bạn không bị ảnh hưởng.";
            main.Tag = "uninstall";
            return;
        }
        main.Text = Program.Installed ? "Cập nhật" : "Cài đặt";
        main.Enabled = ok;
        second.Text = Program.Installed ? "Gỡ cài đặt" : "Thoát";
        second.Tag = Program.Installed ? "uninstall" : null;
        status.Text = obs + "\nThư mục cài: " + Program.Target;
    }

    static Label MakeLabel(string text, int x, int y, int w, int h, Font font, Color color)
    {
        Label l = new Label();
        l.Text = text;
        l.SetBounds(x, y, w, h);
        l.Font = font;
        l.ForeColor = color;
        return l;
    }

    static void Style(Button b, int x, int y, Color color)
    {
        b.SetBounds(x, y, 150, 38);
        b.FlatStyle = FlatStyle.Flat;
        b.FlatAppearance.BorderSize = 0;
        b.BackColor = color;
        b.ForeColor = Text1;
    }

    void OnMain(object sender, EventArgs e)
    {
        if (finished)
        {
            Close();
            return;
        }
        Work((main.Tag as string) == "uninstall");
    }

    void OnSecond(object sender, EventArgs e)
    {
        if (!finished && (second.Tag as string) == "uninstall") Work(true);
        else Close();
    }

    void Work(bool uninstall)
    {
        Cursor = Cursors.WaitCursor;
        try
        {
            Program.Run(uninstall);
        }
        catch (Win32Exception)
        {
            status.Text = "Bạn đã từ chối quyền quản trị nên chưa có gì thay đổi.";
            return;
        }
        catch (Exception ex)
        {
            status.Text = "Không thực hiện được: " + ex.Message;
            return;
        }
        finally { Cursor = Cursors.Default; }

        finished = true;
        main.Text = "Đóng";
        second.Visible = false;
        bool open = Program.ObsRunning();
        status.ForeColor = Text1;
        if (uninstall)
        {
            status.Text = "Đã gỡ plugin khỏi OBS." + (open ? "\nOBS đang mở, plugin sẽ mất hẳn ở lần mở sau." : "");
            return;
        }
        status.Text = (open ? "Đã cài xong. OBS đang mở: tắt rồi mở lại OBS để nhận bản này.\n" : "Đã cài xong. Trong OBS:\n") +
            "1. Khung \"Màn dọc 9:16\" tự hiện ở lần đầu, lần sau mở ở menu Docks\n" +
            "2. Bấm dấu + để tạo nguồn mới hoặc lấy từ màn chính sang\n" +
            "3. Settings > Hotkeys, tìm \"Màn dọc\" để gán phím ghi hình và camera ảo";
    }
}
