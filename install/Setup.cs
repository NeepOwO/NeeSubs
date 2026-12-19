using System;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Reflection;
using System.Globalization;
using System.Threading;
using System.Threading.Tasks;
using System.Security.Cryptography;
using System.Windows.Forms;
using Microsoft.Win32;

[assembly: AssemblyTitle("NeeSubs Setup")]
[assembly: AssemblyProduct("NeeSubs")]
[assembly: AssemblyVersion("0.4.4.0")]

internal static class Setup {
    const string Title = "NeeSubs";
    const string Notice = "VB-CABLE by VB-Audio • www.vb-cable.com\nVB-CABLE is a donationware, all participations are welcome.\nSupport VB-Audio at https://vb-audio.com/Services/licensing.htm";
    static readonly string root = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.CommonApplicationData),
                                                @"obs-studio\plugins\obs-virtual-mic");
    static void Copy(string resource, string path) {
        Directory.CreateDirectory(Path.GetDirectoryName(path));
        using (Stream data = Assembly.GetExecutingAssembly().GetManifestResourceStream(resource))
        using (var file = File.Create(path)) data.CopyTo(file);
    }

    static void Driver() {
        string work = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles),
            "OBS Virtual Mic","VB-CABLE-46");
        string zip = Path.Combine(work,"VBCABLE_Driver_Pack46.zip");
        Copy("vbcable", zip);
        using (var archive = ZipFile.OpenRead(zip)) {
            foreach (var item in archive.Entries) {
                if (item.FullName != item.Name) throw new InvalidDataException();
                item.ExtractToFile(Path.Combine(work,item.Name),true);
            }
        }
        using (var process = Process.Start(new ProcessStartInfo(Path.Combine(work,"VBCABLE_Setup_x64.exe")) {
            WorkingDirectory=work, UseShellExecute=false
        })) process.WaitForExit();
    }

    static bool Installed() {
        using (var key = Registry.LocalMachine.OpenSubKey(@"SYSTEM\CurrentControlSet\Services\VBAudioVACMME"))
            return key != null;
    }

    static bool Confirm(string message, bool existing, out bool installCable) {
        using (var dialog = new Form {
            Text = Title, StartPosition = FormStartPosition.CenterScreen,
            FormBorderStyle = FormBorderStyle.FixedDialog, MaximizeBox = false, MinimizeBox = false,
            AutoSize = true, AutoSizeMode = AutoSizeMode.GrowAndShrink, Padding = new Padding(16),
            Font = System.Drawing.SystemFonts.MessageBoxFont
        }) {
            var layout = new FlowLayoutPanel { AutoSize = true, FlowDirection = FlowDirection.TopDown, WrapContents = false };
            var buttons = new FlowLayoutPanel { AutoSize = true, Anchor = AnchorStyles.Right };
            var install = new Button { Text = "Install", AutoSize = true, DialogResult = DialogResult.OK };
            var cancel = new Button { Text = "Cancel", AutoSize = true, DialogResult = DialogResult.Cancel };
            layout.Controls.Add(new Label { Text = message, AutoSize = true, MaximumSize = new System.Drawing.Size(440,0), Padding = new Padding(0,0,0,14) });
            var cable = new CheckBox {
                Text = existing ? "VB-CABLE already installed" : "Install VB-CABLE (optional)",
                Checked = !existing, Enabled = !existing, AutoSize = true
            };
            layout.Controls.Add(cable);
            buttons.Controls.Add(install);
            buttons.Controls.Add(cancel);
            layout.Controls.Add(buttons);
            dialog.Controls.Add(layout);
            dialog.AcceptButton = install;
            dialog.CancelButton = cancel;
            bool accepted = dialog.ShowDialog() == DialogResult.OK;
            installCable = accepted && !existing && cable.Checked;
            return accepted;
        }
    }

    static void InstallFile(string resource, string path) {
        Copy(resource, path);
        using (var hash = SHA256.Create())
        using (var expected = Assembly.GetExecutingAssembly().GetManifestResourceStream(resource))
        using (var actual = File.OpenRead(path)) {
            if (!System.Linq.Enumerable.SequenceEqual(hash.ComputeHash(expected), hash.ComputeHash(actual)))
                throw new IOException("Could not verify " + path);
        }
    }

    static void InstallPlugin(string folder) {
        string path = Path.Combine(folder,"obs-virtual-mic.dll");
        InstallFile("plugin",path);
        // OBS 33 discovers the DLL beside data/. Remove only our verified predecessor's old path.
        string legacy = Path.Combine(folder,@"bin\64bit\obs-virtual-mic.dll");
        if (File.Exists(legacy)) File.Delete(legacy);
    }

    static int RunSetup(bool existing, bool installCable, string current) {
        int result = 1;
        using (var window = new Form {
            Text = Title, StartPosition = FormStartPosition.CenterScreen, ControlBox = false,
            FormBorderStyle = FormBorderStyle.FixedDialog, ClientSize = new System.Drawing.Size(490,240),
            Font = System.Drawing.SystemFonts.MessageBoxFont
        }) {
            var progress = new ProgressBar { Left=20, Top=20, Width=450, Height=16, Maximum=3 };
            var status = new Label { Left=20, Top=52, Width=450, Height=130, AutoEllipsis=true, UseMnemonic=false };
            var finish = new Button { Left=370, Top=193, Width=100, Height=30, Text="Finish", Enabled=false };
            finish.Click += (sender,args) => window.Close();
            window.Controls.AddRange(new Control[]{ progress, status, finish });
            window.FormClosing += (sender,args) => {
                if (!finish.Enabled && args.CloseReason == CloseReason.UserClosing) args.Cancel = true;
            };
            window.Shown += async (sender,args) => {
                try {
                    status.Text = existing ? "Step 1 of 3 - VB-CABLE detected." : !installCable ? "Step 1 of 3 - Driver installation skipped." :
                        "Step 1 of 3 - Waiting for VB-Audio Setup.\n\nClick Install Driver and close the VB-Audio dialog. Plugin installation will continue automatically.";
                    if (installCable) {
                        await Task.Run((Action)Driver);
                        window.Activate();
                        status.Text = "Step 1 of 3 - Checking VB-CABLE installation...";
                        for (int i=0; i<10 && !Installed(); ++i) await Task.Delay(500);
                        current = Endpoint.Name();
                        if (!Installed() && current == null)
                            throw new Exception("VB-CABLE was not detected. The plugin was not installed. If you finished driver setup, restart Windows and run this installer again.");
                    }
                    progress.Value = 1;
                    status.Text = "Step 2 of 3 - Installing NeeSubs and translations...";
                    await Task.Run(() => {
                        InstallFile("ru",Path.Combine(root,@"data\locale\ru-RU.ini"));
                        InstallFile("en",Path.Combine(root,@"data\locale\en-US.ini"));
                    });
                    progress.Value = 2;
                    status.Text = "Step 3 of 3 - Installing and verifying the OBS plugin...";
                    await Task.Run(() => InstallPlugin(root));
                    progress.Value = 3;
                    window.Text = Title + " - Setup complete";
                    status.Text = "NeeSubs installed and verified.\n\n" +
                        (installCable || (existing && current == null) ? "Restart Windows before opening OBS Studio.\n" : "") +
                        "Open OBS Studio 33 and select Docks > NeeSubs.\n\n" +
                        (!existing && !installCable
                            ? "VB-CABLE was skipped. Captions can use a microphone selected in Chrome. Virtual microphone output requires a compatible driver."
                            : "Microphone for other apps: " + (String.IsNullOrEmpty(current) ? "CABLE Output (VB-Audio Virtual Cable)" : current));
                    result = 0;
                } catch (Exception ex) {
                    window.Text = Title + " - Setup failed";
                    status.Text = "Setup could not finish.\n\n" + ex.Message;
                    finish.Text = "Close";
                }
                finish.Enabled = true;
                window.AcceptButton = finish;
                window.Activate();
                window.BringToFront();
                finish.Focus();
            };
            Application.Run(window);
        }
        return result;
    }

    [STAThread]
    static int Main() {
        Thread.CurrentThread.CurrentUICulture = CultureInfo.GetCultureInfo("en-US");
        Application.EnableVisualStyles();
        try {
            if (Process.GetProcessesByName("obs64").Length!=0)
                throw new Exception("Close OBS Studio before installing the plugin.");
            string current = Endpoint.Name();
            bool existing = current != null || Installed();
            string prompt = existing
                ? "Install the plugin using your existing VB-CABLE? Other apps using this cable will share the same audio."
                : "Install NeeSubs for OBS Studio 33. Leave the box checked to install VB-CABLE for virtual microphone output, or clear it to install only the plugin.";
            bool installCable;
            if (!Confirm(prompt + "\n\n" + Notice, existing, out installCable)) return 0;
            return RunSetup(existing, installCable, current);
        } catch (Exception ex) {
            MessageBox.Show(ex.Message,Title,MessageBoxButtons.OK,MessageBoxIcon.Error);
            return 1;
        }
    }
}
