// Bo cai Man Doc 9:16 ban rieng cho XScan Studio. Bien dich bang csc.exe co san trong Windows (C# 5).
// Tham so: /S (im lang)  /uninstall  /P=<thu muc XScan Studio>
using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Reflection;
using System.Security.Principal;
using System.Windows.Forms;
using Microsoft.Win32;

[assembly: AssemblyTitle("Màn dọc 9:16 cho XScan Studio")]
[assembly: AssemblyProduct("Màn dọc 9:16")]
[assembly: AssemblyVersion("1.3.1.0")]
[assembly: AssemblyFileVersion("1.3.1.0")]

/// Mot thu muc XScan Studio
class Target
{
    public string Dir, Name, Problem;
    public bool Ok { get { return Problem == null; } }
}

static class Program
{
    public const string Version = "1.3.1";
    const string Id = "man-doc-916";
    static readonly Version MinVersion = new Version(32, 2);

    static string dir; // thu muc goc cua ban XScan dang lam viec

    static string DllIn(string dir) { return Path.Combine(dir, @"obs-plugins\64bit\" + Id + ".dll"); }
    static string Dll { get { return DllIn(dir); } }
    public static bool InstalledIn(Target t)
    {
        return File.Exists(DllIn(t.Dir));
    }

    [STAThread]
    static int Main(string[] args)
    {
        bool silent = false, uninstall = false;
        foreach (string a in args)
        {
            if (a.Equals("/S", StringComparison.OrdinalIgnoreCase)) silent = true;
            else if (a.Equals("/uninstall", StringComparison.OrdinalIgnoreCase)) uninstall = true;
            else if (a.StartsWith("/P=", StringComparison.OrdinalIgnoreCase)) dir = Clean(a.Substring(3));
        }
        if (silent)
        {
            try
            {
                if (dir == null || !IsXScan(dir)) return 3;
                if (Running(dir)) return 2;
                if (uninstall) Uninstall(); else Install();
                return 0;
            }
            catch (Exception) { return 1; }
        }
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        Application.Run(new MainForm());
        return 0;
    }

    static string Clean(string dir)
    {
        string full = Path.GetFullPath(dir.Trim().Trim('"'));
        return full.Length > 3 ? full.TrimEnd('\\', '/') : full;
    }

    static string ExeIn(string dir) { return Path.Combine(dir, @"bin\64bit\obs64.exe"); }

    static bool IsXScan(string dir)
    {
        if (!File.Exists(ExeIn(dir))) return false;
        string name = FileVersionInfo.GetVersionInfo(ExeIn(dir)).ProductName;
        return name != null && name.IndexOf("XScan", StringComparison.OrdinalIgnoreCase) >= 0;
    }

    /// Thu muc goc cua cac OBS dang chay; null trong danh sach = khong doc duoc duong dan
    static List<string> RunningRoots()
    {
        List<string> roots = new List<string>();
        foreach (Process p in Process.GetProcessesByName("obs64"))
        {
            using (p)
            {
                string root = null;
                try { root = Path.GetDirectoryName(Path.GetDirectoryName(Path.GetDirectoryName(p.MainModule.FileName))); }
                catch (Win32Exception) { }
                catch (InvalidOperationException) { continue; } // vua dong xong
                roots.Add(root);
            }
        }
        return roots;
    }

    /// Chi tinh dung ban OBS sap cai: OBS khac dang mo thi khong anh huong
    public static bool Running(string dir)
    {
        foreach (string root in RunningRoots())
        {
            if (root == null) return true;
            if (root.Equals(dir, StringComparison.OrdinalIgnoreCase)) return true;
        }
        return false;
    }

    static string VersionProblem(string exe)
    {
        FileVersionInfo v = FileVersionInfo.GetVersionInfo(exe);
        Version found = new Version(v.FileMajorPart, v.FileMinorPart);
        return found < MinVersion ? "bản " + found + " quá cũ, cần " + MinVersion + " trở lên" : null;
    }

    static string NameOf(string exe)
    {
        FileVersionInfo v = FileVersionInfo.GetVersionInfo(exe);
        return v.ProductName.Trim() + " " + v.ProductVersion;
    }

    public static Target TargetIn(string dir)
    {
        dir = Clean(dir);
        if (!IsXScan(dir)) return null;
        Target t = new Target();
        t.Dir = dir;
        t.Name = NameOf(ExeIn(dir));
        t.Problem = VersionProblem(ExeIn(dir));
        return t;
    }

    /// Tim nhanh: chi nhin vai tang thu muc o nhung cho hay giai nen, khong quet ca o dia
    static void Look(string dir, int depth, List<Target> into)
    {
        try
        {
            if (string.IsNullOrEmpty(dir) || !Directory.Exists(dir)) return;
            if (File.Exists(ExeIn(dir)))
            {
                foreach (Target t in into)
                    if (t.Dir.Equals(Clean(dir), StringComparison.OrdinalIgnoreCase)) return;
                Target found = TargetIn(dir);
                if (found != null) into.Add(found);
                return;
            }
            if (depth == 0) return;
            foreach (string sub in Directory.GetDirectories(dir)) Look(sub, depth - 1, into);
        }
        catch (IOException) { }
        catch (UnauthorizedAccessException) { }
    }

    public static List<Target> FindTargets()
    {
        List<Target> all = new List<Target>();
        foreach (string root in RunningRoots()) Look(root, 0, all);
        string home = Environment.GetFolderPath(Environment.SpecialFolder.UserProfile);
        string downloads = Registry.GetValue(
            @"HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Explorer\User Shell Folders",
            "{374DE290-123F-4565-9164-39C4925E467B}", null) as string;
        Look(Path.GetDirectoryName(Assembly.GetExecutingAssembly().Location), 2, all);
        Look(downloads ?? Path.Combine(home, "Downloads"), 2, all);
        Look(Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory), 2, all);
        Look(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), 2, all);
        foreach (DriveInfo d in DriveInfo.GetDrives())
            if (d.DriveType == DriveType.Fixed && d.IsReady) Look(d.RootDirectory.FullName, 1, all);
        return all;
    }

    static bool IsAdmin()
    {
        using (WindowsIdentity id = WindowsIdentity.GetCurrent())
            return new WindowsPrincipal(id).IsInRole(WindowsBuiltInRole.Administrator);
    }

    public static void Install()
    {
        Directory.CreateDirectory(Path.GetDirectoryName(Dll));

        // Ghi ra file tam roi moi thay, de loi giua chung khong lam hong ban dang dung
        string temp = Dll + ".new";
        using (Stream src = Assembly.GetExecutingAssembly().GetManifestResourceStream("plugin.dll"))
        using (FileStream dst = File.Create(temp))
            src.CopyTo(dst);
        if (File.Exists(Dll)) File.Delete(Dll);
        File.Move(temp, Dll);
    }

    public static void Uninstall()
    {
        if (File.Exists(Dll)) File.Delete(Dll);
    }

    /// Chay viec can lam; neu Windows tu choi quyen ghi thi hoi quyen quan tri roi lam lai.
    public static void Run(bool uninstall, string target)
    {
        dir = target;
        try
        {
            if (uninstall) Uninstall(); else Install();
        }
        catch (UnauthorizedAccessException)
        {
            if (IsAdmin()) throw;
            ProcessStartInfo psi = new ProcessStartInfo(Assembly.GetExecutingAssembly().Location,
                "/S" + (uninstall ? " /uninstall" : "") + " \"/P=" + dir + "\"");
            psi.Verb = "runas";
            psi.UseShellExecute = true;
            using (Process p = Process.Start(psi))
            {
                p.WaitForExit();
                if (p.ExitCode != 0) throw new IOException("Không ghi được vào " + Path.GetDirectoryName(Dll));
            }
        }
    }
}

class MainForm : Form
{
    readonly Label status = new Label();
    readonly Button main = new Button();
    readonly Button second = new Button();
    readonly FlowLayoutPanel list = new FlowLayoutPanel();
    readonly Button browse = new Button();
    string openDir; // ban XScan se mo sau khi cai
    bool finished;

    static readonly Color Back = Color.FromArgb(29, 31, 38), Panel = Color.FromArgb(39, 42, 51),
        Accent = Color.FromArgb(40, 76, 184), Text1 = Color.White, Text2 = Color.FromArgb(190, 194, 205);

    public MainForm()
    {
        AutoScaleDimensions = new SizeF(96, 96);
        AutoScaleMode = AutoScaleMode.Dpi;
        ClientSize = new Size(560, 520);
        FormBorderStyle = FormBorderStyle.FixedSingle;
        MaximizeBox = false;
        StartPosition = FormStartPosition.CenterScreen;
        BackColor = Back;
        ForeColor = Text1;
        Font = new Font("Segoe UI", 10f);
        Text = "Cài đặt Màn dọc 9:16 cho XScan";
        try { Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath); } catch (Exception) { }

        Controls.Add(MakeLabel("Màn dọc 9:16", 28, 22, 500, 38, new Font("Segoe UI Semibold", 18f), Text1));
        Controls.Add(MakeLabel("Bản riêng cho XScan Studio, phiên bản " + Program.Version, 30, 62, 500, 24, Font, Text2));

        Label about = MakeLabel(
            "•  Thêm một màn hình dọc ngay trong XScan, luôn đúng tỷ lệ 9:16\n" +
            "•  Tạo nguồn mới hoặc lấy từ màn chính sang, kéo thả để dàn cảnh\n" +
            "•  Ghi hình riêng ra file dọc\n" +
            "•  Đưa màn dọc ra camera ảo", 0, 0, 500, 112, Font, Text1);
        about.Padding = new Padding(16, 12, 16, 8);
        about.BackColor = Panel;
        about.Location = new Point(30, 100);
        Controls.Add(about);

        status.SetBounds(30, 372, 500, 84);
        status.ForeColor = Text2;
        Controls.Add(status);

        Style(main, 380, 464, Accent);
        Style(second, 220, 464, Panel);
        main.Click += OnMain;
        second.Click += OnSecond;
        AcceptButton = main;
        Controls.Add(main);
        Controls.Add(second);

        Controls.Add(MakeLabel("Cài vào:", 30, 222, 200, 24, Font, Text2));
        list.SetBounds(30, 248, 500, 116);
        list.FlowDirection = FlowDirection.TopDown;
        list.WrapContents = false;
        list.AutoScroll = true;
        Controls.Add(list);
        Style(browse, 380, 216, Panel);
        browse.Height = 28;
        browse.Text = "Chọn thư mục…";
        browse.Click += OnBrowse;
        Controls.Add(browse);

        main.Text = "Cài đặt";
        second.Text = "Gỡ cài đặt";
        second.Tag = "uninstall";
        foreach (Target t in Program.FindTargets()) AddTarget(t);
        if (list.Controls.Count == 0)
            status.Text = "Không tìm thấy XScan Studio. Hãy giải nén nó ra trước, sau đó " +
                "bấm \"Chọn thư mục…\" rồi chỉ tới thư mục đó.";
        Refresh(null, null);
    }

    CheckBox AddTarget(Target t)
    {
        CheckBox c = new CheckBox();
        c.Tag = t;
        c.Size = new Size(474, 46);
        c.ForeColor = Text1;
        c.Enabled = c.Checked = t.Ok;
        c.AutoEllipsis = true;
        c.CheckedChanged += Refresh;
        Describe(c);
        list.Controls.Add(c);
        return c;
    }

    static void Describe(CheckBox c)
    {
        Target t = (Target)c.Tag;
        c.Text = t.Name + (t.Ok ? (Program.InstalledIn(t) ? "  (đã có plugin)" : "") : "  (" + t.Problem + ")") +
            "\n" + t.Dir;
    }

    List<CheckBox> Chosen(bool onlyInstalled)
    {
        List<CheckBox> r = new List<CheckBox>();
        foreach (CheckBox c in list.Controls)
            if (c.Checked && (!onlyInstalled || Program.InstalledIn((Target)c.Tag))) r.Add(c);
        return r;
    }

    void Refresh(object sender, EventArgs e)
    {
        main.Enabled = Chosen(false).Count > 0;
        second.Enabled = Chosen(true).Count > 0;
    }

    void OnBrowse(object sender, EventArgs e)
    {
        using (FolderBrowserDialog d = new FolderBrowserDialog())
        {
            d.Description = "Chọn thư mục của XScan Studio (thư mục có chứa bin và obs-plugins)";
            d.ShowNewFolderButton = false;
            if (d.ShowDialog(this) != DialogResult.OK) return;
            Target t = Program.TargetIn(d.SelectedPath);
            if (t == null)
            {
                status.Text = "Thư mục này không phải XScan Studio.";
                return;
            }
            status.Text = "";
            foreach (CheckBox c in list.Controls)
                if (string.Equals(((Target)c.Tag).Dir, t.Dir, StringComparison.OrdinalIgnoreCase))
                {
                    c.Checked = t.Ok;
                    list.ScrollControlIntoView(c);
                    return;
                }
            list.ScrollControlIntoView(AddTarget(t));
            Refresh(null, null);
        }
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
            OpenXScan();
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
        List<Target> targets = new List<Target>();
        foreach (CheckBox c in Chosen(uninstall)) targets.Add((Target)c.Tag);

        foreach (Target t in targets)
            while (Program.Running(t.Dir))
            {
                if (MessageBox.Show(this, t.Name + " đang mở. Hãy đóng lại rồi bấm Retry.", Text,
                    MessageBoxButtons.RetryCancel, MessageBoxIcon.Warning) == DialogResult.Cancel) return;
            }
        Cursor = Cursors.WaitCursor;
        string doing = "";
        try
        {
            foreach (Target t in targets)
            {
                doing = t.Name;
                Program.Run(uninstall, t.Dir);
            }
        }
        catch (Win32Exception)
        {
            status.Text = doing + ": bạn đã từ chối quyền quản trị nên chưa thay đổi gì ở đây.";
            return;
        }
        catch (Exception ex)
        {
            status.Text = doing + ": không thực hiện được. " + ex.Message;
            return;
        }
        finally
        {
            Cursor = Cursors.Default;
            foreach (CheckBox c in list.Controls) Describe(c);
        }

        openDir = targets[0].Dir;
        list.Enabled = browse.Enabled = false;
        finished = true;
        second.Text = "Đóng";
        second.Enabled = true;
        status.ForeColor = Text1;
        if (uninstall)
        {
            status.Text = "Đã gỡ plugin.";
            main.Visible = false;
            return;
        }
        status.Text = "Đã cài xong. Trong XScan:\n" +
            "1. Khung \"Màn dọc 9:16\" tự hiện ở lần mở đầu; lần sau mở bằng Docks hoặc Tools\n" +
            "2. Bấm dấu + để tạo nguồn mới hoặc lấy từ màn chính sang\n" +
            "3. Settings > Hotkeys, tìm \"Màn dọc\" để gán phím ghi hình và camera ảo";
        main.Text = "Mở XScan";
    }

    void OpenXScan()
    {
        string exe = Path.Combine(openDir, @"bin\64bit\obs64.exe");
        ProcessStartInfo psi = new ProcessStartInfo(exe);
        psi.WorkingDirectory = Path.GetDirectoryName(exe); // OBS can dung thu muc lam viec
        psi.UseShellExecute = true;
        Process.Start(psi).Dispose();
    }
}
