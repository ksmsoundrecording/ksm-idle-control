// KSM's idle control - installer / uninstaller (one exe, .NET Framework 4, embedded payload).
//   KSM_Idle_Control_Setup.exe                          interactive installer (no administrator rights unless the game folder is protected)
//   ... /S [/D=<ETS2 folder>]                           silent install
//   ... /uninstall   or   <install folder>\uninstall.exe  uninstall (optionally /S)
//   testing overrides: /APPDIR=<dir> /START=<dir> /NOREG /SKIPGAMECHECK /SHOT=<png of the window>
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Globalization;
using System.IO;
using System.Reflection;
using System.Text.RegularExpressions;
using System.Windows.Forms;
using Microsoft.Win32;

[assembly: AssemblyTitle("KSM's idle control - Setup")]
[assembly: AssemblyProduct("KSM's idle control")]
[assembly: AssemblyCompany("KSM")]
[assembly: AssemblyVersion("1.0.0.0")]
[assembly: AssemblyFileVersion("1.0.0.0")]

namespace KSMIdleControl
{
    class Options
    {
        public bool Silent, Uninstall, NoReg, SkipGameCheck, ElevatedCopy, ElevatedDelete; public string GameDir, AppDir, StartDir, Shot;
        public static Options Parse(string[] args)
        {
            var o = new Options();
            foreach (var a in args)
            {
                string u = a.Trim();
                Func<string, bool> Is = s => u.Equals(s, StringComparison.OrdinalIgnoreCase);
                Func<string, string> Value = s => u.StartsWith(s, StringComparison.OrdinalIgnoreCase) ? u.Substring(s.Length).Trim('"') : null;
                if (Is("/S")) o.Silent = true;
                else if (Is("/uninstall")) o.Uninstall = true;
                else if (Is("/NOREG")) o.NoReg = true;
                else if (Is("/SKIPGAMECHECK")) o.SkipGameCheck = true;
                else if (Is("/ELEVATEDCOPY")) o.ElevatedCopy = true;
                else if (Is("/ELEVATEDDELETE")) o.ElevatedDelete = true;
                else { o.GameDir = Value("/D=") ?? o.GameDir; o.AppDir = Value("/APPDIR=") ?? o.AppDir; o.StartDir = Value("/START=") ?? o.StartDir; o.Shot = Value("/SHOT=") ?? o.Shot; }
            }
            return o;
        }
    }

    static class Program
    {
        [System.Runtime.InteropServices.DllImport("user32.dll")] static extern bool SetProcessDPIAware();

        [STAThread]
        static int Main(string[] args)
        {
            var opt = Options.Parse(args);
            var inst = new Installer(opt);
            if (opt.ElevatedCopy || opt.ElevatedDelete)        // small helper mode, started with administrator rights only when the game folder is protected
            {
                try { if (opt.ElevatedCopy) inst.CopyPlugin(opt.GameDir); else inst.DeletePlugin(opt.GameDir); return 0; } catch { return 1; }
            }
            if (opt.Silent)
            {
                try { if (opt.Uninstall) inst.Uninstall(false); else inst.Install(opt.GameDir ?? inst.FindGame()); return 0; }
                catch (Exception ex) { try { File.WriteAllText(Path.Combine(Path.GetTempPath(), "ksm_setup_error.txt"), ex.ToString()); } catch { } return 1; }
            }
            SetProcessDPIAware();
            Application.EnableVisualStyles(); Application.SetCompatibleTextRenderingDefault(false);
            if (opt.Shot != null)
            {
                using (var f = new SetupForm(inst))
                {
                    f.Show(); Application.DoEvents();
                    using (var b = new Bitmap(f.Width, f.Height)) { f.DrawToBitmap(b, new Rectangle(0, 0, f.Width, f.Height)); b.Save(opt.Shot); }
                }
                return 0;
            }
            Application.Run(opt.Uninstall ? (Form)new UninstallForm(inst) : new SetupForm(inst));
            return 0;
        }
    }

    class Installer
    {
        public const string ProductName = "KSM's idle control";
        public const string FolderName = "KSM idle control";
        public const string PluginFile = "ksm_idle_control.dll";
        public const string Version = "1.0.0";
        const string RegKey = @"SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\KSMIdleControl";
        readonly Options opt;
        public static readonly bool NL = CultureInfo.CurrentUICulture.TwoLetterISOLanguageName == "nl";
        public static string T(string en, string nl) { return NL ? nl : en; }

        public Installer(Options o) { opt = o; }
        public string AppDir { get { return opt.AppDir ?? Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Programs", FolderName); } }
        public string StartDir { get { return opt.StartDir ?? Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Programs), FolderName); } }
        public string DataDir { get { return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "KSMIdleControl"); } }
        public string Manual { get { return Path.Combine(AppDir, "README.txt"); } }

        public static bool IsGameDir(string dir) { return !string.IsNullOrEmpty(dir) && File.Exists(Path.Combine(dir, "bin", "win_x64", "eurotrucks2.exe")); }

        // ---- find Euro Truck Simulator 2 (Steam registry + library folders)
        public string FindGame()
        {
            var libs = new List<string>();
            foreach (var p in SteamRoots()) { libs.Add(p); try { string vdf = Path.Combine(p, "steamapps", "libraryfolders.vdf"); if (File.Exists(vdf)) foreach (Match m in Regex.Matches(File.ReadAllText(vdf), "\"path\"\\s+\"([^\"]+)\"")) libs.Add(m.Groups[1].Value.Replace("\\\\", "\\")); } catch { } }
            foreach (var l in libs) { try { string d = Path.Combine(l, "steamapps", "common", "Euro Truck Simulator 2"); if (IsGameDir(d)) return d; } catch { } }
            return null;
        }
        static IEnumerable<string> SteamRoots()
        {
            var list = new List<string>();
            try { using (var k = Registry.CurrentUser.OpenSubKey(@"Software\Valve\Steam")) { var v = k == null ? null : k.GetValue("SteamPath") as string; if (v != null) list.Add(v.Replace('/', '\\')); } } catch { }
            try { using (var k = Registry.LocalMachine.OpenSubKey(@"SOFTWARE\WOW6432Node\Valve\Steam")) { var v = k == null ? null : k.GetValue("InstallPath") as string; if (v != null) list.Add(v); } } catch { }
            list.Add(@"C:\Program Files (x86)\Steam");
            return list;
        }

        static void Extract(string resource, string path)
        {
            using (var s = Assembly.GetExecutingAssembly().GetManifestResourceStream(resource))
            {
                if (s == null) throw new Exception("Installer resource missing: " + resource);
                Directory.CreateDirectory(Path.GetDirectoryName(path));
                using (var f = File.Create(path)) s.CopyTo(f);
            }
        }
        static void MakeShortcut(string lnk, string target, string args, string icon, string desc)
        {
            Directory.CreateDirectory(Path.GetDirectoryName(lnk));
            Type t = Type.GetTypeFromProgID("WScript.Shell"); object sh = Activator.CreateInstance(t);
            object sc = t.InvokeMember("CreateShortcut", BindingFlags.InvokeMethod, null, sh, new object[] { lnk });
            Type st = sc.GetType();
            st.InvokeMember("TargetPath", BindingFlags.SetProperty, null, sc, new object[] { target });
            if (args != null) st.InvokeMember("Arguments", BindingFlags.SetProperty, null, sc, new object[] { args });
            st.InvokeMember("WorkingDirectory", BindingFlags.SetProperty, null, sc, new object[] { Path.GetDirectoryName(target) });
            st.InvokeMember("IconLocation", BindingFlags.SetProperty, null, sc, new object[] { icon });
            st.InvokeMember("Description", BindingFlags.SetProperty, null, sc, new object[] { desc });
            st.InvokeMember("Save", BindingFlags.InvokeMethod, null, sc, null);
        }

        static string Q(string s) { return "\"" + s + "\""; }
        int RunElevated(string args)
        {
            try { var psi = new ProcessStartInfo(Assembly.GetExecutingAssembly().Location, args) { Verb = "runas", UseShellExecute = true }; using (var p = Process.Start(psi)) { p.WaitForExit(); return p.ExitCode; } }
            catch (System.ComponentModel.Win32Exception) { return -1; }          // the user declined the administrator prompt
        }
        // The plugin goes into the game folder. That is writable without administrator rights in most setups; if not,
        // only this one small step is repeated with administrator rights.
        public void CopyPlugin(string gameDir)
        {
            string plugins = Path.Combine(gameDir, "bin", "win_x64", "plugins");
            try { Directory.CreateDirectory(plugins); Extract("plugin.dll", Path.Combine(plugins, PluginFile)); }
            catch (UnauthorizedAccessException)
            {
                if (opt.ElevatedCopy) throw;
                if (RunElevated("/ELEVATEDCOPY /D=" + Q(gameDir)) != 0) throw new Exception(T("The game folder is protected and needs administrator permission to install the plugin. Permission was not granted.", "De gamemap is beveiligd en heeft beheerdersrechten nodig om de plugin te installeren. Toestemming is niet gegeven."));
            }
        }
        public void DeletePlugin(string gameDir)
        {
            string pl = Path.Combine(gameDir, "bin", "win_x64", "plugins", PluginFile); if (!File.Exists(pl)) return;
            try { File.Delete(pl); }
            catch (UnauthorizedAccessException)
            {
                if (opt.ElevatedDelete) throw;
                if (RunElevated("/ELEVATEDDELETE /D=" + Q(gameDir)) != 0 && File.Exists(pl)) throw new Exception(T("Administrator permission is needed to remove the plugin from the game folder. Permission was not granted.", "Beheerdersrechten zijn nodig om de plugin uit de gamemap te verwijderen. Toestemming is niet gegeven."));
            }
        }

        void RequireGameClosed()
        {
            if (!opt.SkipGameCheck && Process.GetProcessesByName("eurotrucks2").Length > 0) throw new Exception(T("Euro Truck Simulator 2 is running. Close the game and try again.", "Euro Truck Simulator 2 draait. Sluit de game en probeer het opnieuw."));
        }

        // ---- install
        public void Install(string gameDir)
        {
            if (!IsGameDir(gameDir)) throw new Exception(T("That folder does not contain Euro Truck Simulator 2 (bin\\win_x64\\eurotrucks2.exe was not found).", "In die map staat geen Euro Truck Simulator 2 (bin\\win_x64\\eurotrucks2.exe niet gevonden)."));
            RequireGameClosed();
            CopyPlugin(gameDir);

            string app = AppDir; Directory.CreateDirectory(app);
            string ico = Path.Combine(app, "idle.ico");
            Extract("idle.ico", ico);
            Extract("README.txt", Manual);
            string self = Assembly.GetExecutingAssembly().Location, unin = Path.Combine(app, "uninstall.exe");
            if (!string.Equals(Path.GetFullPath(self), Path.GetFullPath(unin), StringComparison.OrdinalIgnoreCase)) File.Copy(self, unin, true);
            File.WriteAllText(Path.Combine(app, "install.txt"), gameDir);

            MakeShortcut(Path.Combine(StartDir, T("Manual", "Handleiding") + ".lnk"), Manual, null, ico, ProductName);
            MakeShortcut(Path.Combine(StartDir, T("Uninstall", "Verwijderen") + ".lnk"), unin, "/uninstall", ico, T("Remove ", "Verwijder ") + ProductName);

            if (!opt.NoReg)
                using (var k = Registry.CurrentUser.CreateSubKey(RegKey))
                {
                    k.SetValue("DisplayName", ProductName); k.SetValue("DisplayVersion", Version); k.SetValue("Publisher", "KSM");
                    k.SetValue("DisplayIcon", ico); k.SetValue("InstallLocation", app); k.SetValue("GameDir", gameDir);
                    k.SetValue("UninstallString", "\"" + unin + "\" /uninstall"); k.SetValue("NoModify", 1, RegistryValueKind.DWord); k.SetValue("NoRepair", 1, RegistryValueKind.DWord);
                }
        }

        // ---- uninstall
        public void Uninstall(bool askSettings)
        {
            string app = AppDir, game = opt.GameDir;
            try { string f = Path.Combine(app, "install.txt"); if (game == null && File.Exists(f)) game = File.ReadAllText(f).Trim(); } catch { }
            if (!opt.NoReg) try { using (var k = Registry.CurrentUser.OpenSubKey(RegKey)) { if (game == null && k != null) game = k.GetValue("GameDir") as string; } } catch { }
            RequireGameClosed();
            if (game != null) { try { DeletePlugin(game); } catch (Exception ex) { throw new Exception(T("Could not remove the plugin: ", "Kon de plugin niet verwijderen: ") + ex.Message); } }
            try { if (Directory.Exists(StartDir)) Directory.Delete(StartDir, true); } catch { }
            if (!opt.NoReg) try { Registry.CurrentUser.DeleteSubKey(RegKey, false); } catch { }
            if (askSettings) { try { if (Directory.Exists(DataDir) && MessageBox.Show(T("Also delete your settings?", "Ook je instellingen verwijderen?"), ProductName, MessageBoxButtons.YesNo, MessageBoxIcon.Question) == DialogResult.Yes) Directory.Delete(DataDir, true); } catch { } }
            // remove the program folder; the running uninstaller deletes itself through a delayed command
            try { foreach (var f in new[] { "idle.ico", "README.txt", "install.txt" }) { string p = Path.Combine(app, f); if (File.Exists(p)) File.Delete(p); } } catch { }
            string self = Assembly.GetExecutingAssembly().Location;
            if (string.Equals(Path.GetDirectoryName(Path.GetFullPath(self)), Path.GetFullPath(app).TrimEnd('\\'), StringComparison.OrdinalIgnoreCase))
                Process.Start(new ProcessStartInfo("cmd.exe", "/c ping 127.0.0.1 -n 3 > nul & del /f /q \"" + self + "\" & rmdir \"" + app + "\"") { CreateNoWindow = true, WindowStyle = ProcessWindowStyle.Hidden, UseShellExecute = false, WorkingDirectory = Path.GetTempPath() });
            else { try { File.Delete(Path.Combine(app, "uninstall.exe")); Directory.Delete(app); } catch { } }
        }

        public static Image LoadImage(string name) { try { using (var s = Assembly.GetExecutingAssembly().GetManifestResourceStream(name)) return s == null ? null : new Bitmap(Image.FromStream(s)); } catch { return null; } }
        public static Icon LoadIcon() { try { using (var s = Assembly.GetExecutingAssembly().GetManifestResourceStream("idle.ico")) return s == null ? null : new Icon(s); } catch { return null; } }
    }

    class SetupForm : Form
    {
        static readonly Color Navy = Color.FromArgb(21, 0, 124), Blue = Color.FromArgb(10, 122, 255), Grey = Color.FromArgb(96, 96, 112), Paper = Color.FromArgb(246, 246, 251);
        readonly Installer inst; readonly float k; TextBox txtGame; CheckBox chkManual; Button btnInstall, btnClose, btnBrowse; Label lblStatus;
        static string T(string en, string nl) { return Installer.T(en, nl); }
        int S(int v) { return (int)Math.Round(v * k); }
        T Place<T>(T c, int x, int y, int w, int h, Control into = null) where T : Control { c.SetBounds(S(x), S(y), S(w), S(h)); (into ?? this).Controls.Add(c); return c; }

        Button MakeButton(string text, bool primary)
        {
            var b = new Button { Text = text, FlatStyle = FlatStyle.Flat, BackColor = primary ? Navy : Color.White, ForeColor = primary ? Color.White : Navy, Cursor = Cursors.Hand, UseVisualStyleBackColor = false };
            b.FlatAppearance.BorderColor = Navy; b.FlatAppearance.BorderSize = 1; b.FlatAppearance.MouseOverBackColor = primary ? Color.FromArgb(44, 24, 170) : Color.FromArgb(232, 232, 250);
            return b;
        }

        public SetupForm(Installer i)
        {
            inst = i;
            using (var g = CreateGraphics()) k = g.DpiX / 96f;
            Text = Installer.ProductName + " - Setup"; Font = new Font("Segoe UI", 9.5f); BackColor = Paper; ClientSize = new Size(S(600), S(520));
            FormBorderStyle = FormBorderStyle.FixedSingle; MaximizeBox = false; StartPosition = FormStartPosition.CenterScreen; var ic = Installer.LoadIcon(); if (ic != null) Icon = ic;

            var head = Place(new Panel { BackColor = Color.White }, 0, 0, 600, 156);
            var logo = Installer.LoadImage("logo.png");
            if (logo != null) Place(new PictureBox { Image = logo, SizeMode = PictureBoxSizeMode.Zoom }, 24, 10, 330, 136, head);
            Place(new Label { Text = T("Version ", "Versie ") + Installer.Version + "\nEuro Truck Simulator 2", ForeColor = Grey, TextAlign = ContentAlignment.BottomRight }, 390, 96, 186, 44, head);
            var line = Place(new Panel(), 0, 156, 600, 4);
            line.Paint += (s, e) => { using (var br = new LinearGradientBrush(line.ClientRectangle, Navy, Blue, 0f)) e.Graphics.FillRectangle(br, line.ClientRectangle); };

            Place(new Label { Text = T("Set the engine speed while standing still, like on a real truck.", "Stel stilstaand het toerental in, zoals op een echte truck."), Font = new Font("Segoe UI Semibold", 11.5f), ForeColor = Navy }, 24, 176, 560, 26);
            string[,] rows = {
                { T("Cruise +", "Cruise +"), T("higher, in steps of 50 rpm (hold to keep going)", "hoger, in stappen van 50 toeren (vasthouden loopt door)") },
                { T("Cruise −", "Cruise −"), T("lower, back to idle switches it off", "lager, terug op stationair is uit") },
                { T("Brake / clutch", "Rem / koppeling"), T("off at once; also when you select a gear", "direct uit; ook als je een versnelling kiest") },
            };
            for (int r = 0; r < 3; r++)
            {
                Place(new Label { Text = rows[r, 0], Font = new Font("Segoe UI", 9.5f, FontStyle.Bold), ForeColor = Blue }, 24, 210 + r * 24, 128, 22);
                Place(new Label { Text = rows[r, 1] }, 156, 210 + r * 24, 424, 22);
            }
            Place(new Label { Text = T("Uses the cruise control buttons you set in the game: wheel, keyboard, mouse or gamepad.", "Gebruikt de cruisecontrol-knoppen die je in de game hebt ingesteld: stuur, toetsenbord, muis of gamepad."), ForeColor = Grey }, 24, 288, 556, 40);

            Place(new Label { Text = T("Euro Truck Simulator 2 folder", "Map van Euro Truck Simulator 2"), Font = new Font("Segoe UI", 9.5f, FontStyle.Bold) }, 24, 336, 400, 22);
            txtGame = Place(new TextBox { Text = inst.FindGame() ?? "" }, 24, 362, 448, 26);
            btnBrowse = Place(MakeButton(T("Browse...", "Bladeren..."), false), 480, 360, 96, 28);
            btnBrowse.Click += (s, e) => { using (var d = new FolderBrowserDialog { Description = T("Select the Euro Truck Simulator 2 folder", "Kies de map van Euro Truck Simulator 2") }) if (d.ShowDialog() == DialogResult.OK) txtGame.Text = d.SelectedPath; };
            chkManual = Place(new CheckBox { Text = T("Open the manual when finished", "Handleiding openen als de installatie klaar is"), Checked = true }, 24, 396, 500, 24);
            lblStatus = Place(new Label { ForeColor = Grey }, 24, 424, 556, 44);
            btnInstall = Place(MakeButton(T("Install", "Installeren"), true), 364, 474, 108, 32); btnInstall.Click += (s, e) => DoInstall();
            btnClose = Place(MakeButton(T("Cancel", "Annuleren"), false), 480, 474, 96, 32); btnClose.Click += (s, e) => Close();
            AcceptButton = btnInstall; ActiveControl = btnInstall;
            if (string.IsNullOrEmpty(txtGame.Text)) lblStatus.Text = T("ETS2 was not found automatically. Use Browse to select the game folder (the one that contains 'bin').", "ETS2 is niet automatisch gevonden. Kies met Bladeren de gamemap (de map met 'bin').");
        }
        void DoInstall()
        {
            try
            {
                btnInstall.Enabled = false; lblStatus.ForeColor = Grey; lblStatus.Text = T("Installing...", "Installeren..."); Application.DoEvents();
                inst.Install(txtGame.Text.Trim().Trim('"'));
                lblStatus.ForeColor = Color.SeaGreen;
                lblStatus.Text = T("Installed. Start the game; if it asks about the plugin, choose OK. Stand still in neutral and press cruise +.",
                                   "Geïnstalleerd. Start de game; vraagt die iets over de plugin, kies OK. Sta stil in neutraal en druk op cruise +.");
                btnInstall.Visible = false; btnBrowse.Enabled = txtGame.Enabled = false; btnClose.Text = T("Finish", "Voltooien"); AcceptButton = btnClose;
                if (chkManual.Checked) { try { Process.Start("notepad.exe", "\"" + inst.Manual + "\""); } catch { } }
                chkManual.Enabled = false;
            }
            catch (Exception ex) { lblStatus.ForeColor = Color.Firebrick; lblStatus.Text = ex.Message; btnInstall.Enabled = true; }
        }
    }

    class UninstallForm : Form
    {
        public UninstallForm(Installer inst)
        {
            ShowInTaskbar = false; WindowState = FormWindowState.Minimized; Opacity = 0;
            Shown += (s, e) =>
            {
                try
                {
                    if (MessageBox.Show(Installer.T("Remove ", "Verwijder ") + Installer.ProductName + "?", Installer.ProductName, MessageBoxButtons.YesNo, MessageBoxIcon.Question) == DialogResult.Yes)
                    { inst.Uninstall(true); MessageBox.Show(Installer.T("Removed.", "Verwijderd."), Installer.ProductName, MessageBoxButtons.OK, MessageBoxIcon.Information); }
                }
                catch (Exception ex) { MessageBox.Show(ex.Message, Installer.ProductName, MessageBoxButtons.OK, MessageBoxIcon.Error); }
                Close();
            };
        }
    }
}
