using System;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Windows.Forms;

internal sealed class PakManager : Form
{
    readonly Label status = new Label(), details = new Label();
    readonly Button backup = new Button(), restore = new Button(), verify = new Button();
    string root;
    int bank, pending = -1;
    byte[] expected;

    [STAThread]
    static void Main()
    {
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        Application.Run(new PakManager());
    }

    PakManager()
    {
        Text = "CPAK2040  |  Pack Manager";
        Font = new Font("Segoe UI", 10);
        AutoScaleMode = AutoScaleMode.Dpi;
        BackColor = Color.White;
        ClientSize = new Size(610, 380);
        FormBorderStyle = FormBorderStyle.FixedDialog;
        MaximizeBox = false;
        StartPosition = FormStartPosition.CenterScreen;
        Label title = new Label { Text = "CPAK2040", Font = new Font("Segoe UI", 19, FontStyle.Bold),
                                  ForeColor = Color.FromArgb(15, 82, 88) };
        Place(title, 24, 18, 340, 44);
        Button refresh = new Button { Text = "Refresh drive" };
        Place(refresh, 452, 22, 132, 36);
        status.Font = new Font("Segoe UI", 12, FontStyle.Bold);
        status.ForeColor = Color.FromArgb(24, 53, 68);
        Place(status, 24, 80, 560, 34);
        Place(details, 24, 119, 560, 81);
        backup.Text = "Back up all 40";
        restore.Text = "Restore an MPK...";
        verify.Text = "Verify restore";
        Place(backup, 24, 207, 175, 44);
        Place(restore, 216, 207, 175, 44);
        Place(verify, 408, 207, 175, 44);
        foreach (Button button in new[] { refresh, backup, restore, verify })
        {
            button.FlatStyle = FlatStyle.Flat;
            button.FlatAppearance.BorderSize = 0;
            button.Cursor = Cursors.Hand;
            button.EnabledChanged += delegate { Style(button); };
            Style(button);
        }
        Place(new Label { Text = "Standalone Pico only. Never use USB while connected to a controller.\r\n\r\nAfter startup, hold BOOTSEL for 2 seconds once for backup or twice for restore. Leave about half a second between holds, then click Refresh drive.",
                          ForeColor = Color.DimGray }, 24, 270, 565, 96);
        refresh.Click += delegate { Run(RefreshDrive); };
        backup.Click += delegate { Run(BackupAll); };
        restore.Click += delegate { Run(RestoreOne); };
        verify.Click += delegate { Run(Verify); };
        Shown += delegate { Run(RefreshDrive); };
    }

    static void Style(Button button)
    {
        button.BackColor = button.Enabled ? Color.FromArgb(15, 82, 88) : Color.FromArgb(238, 242, 244);
        button.ForeColor = button.Enabled ? Color.White : Color.DimGray;
    }

    void Place(Control c, int x, int y, int width, int height)
    {
        c.SetBounds(x, y, width, height);
        Controls.Add(c);
    }

    void Run(Action action)
    {
        try { UseWaitCursor = true; action(); }
        catch (Exception ex)
        {
            DisableActions();
            status.Text = "Operation stopped";
            details.Text = ex.Message;
            MessageBox.Show(this, ex.Message + (expected == null ? "" :
                "\n\nDo not retry until you check the pack in backup mode."), Text,
                MessageBoxButtons.OK, MessageBoxIcon.Warning);
        }
        finally { UseWaitCursor = false; }
    }

    void DisableActions()
    {
        backup.Enabled = restore.Enabled = verify.Enabled = false;
    }

    void RefreshDrive()
    {
        DisableActions();
        var drives = DriveInfo.GetDrives().Where(d => d.DriveType == DriveType.Removable &&
            d.IsReady && d.VolumeLabel == "CPAK2040").ToArray();
        if (drives.Length != 1)
        {
            status.Text = drives.Length == 0 ? "Waiting for CPAK2040" : "Multiple devices found";
            details.Text = "Connect one Pico and enter " + (expected == null ?
                "backup or restore mode." : "backup mode to verify " + PakFiles.Name(pending) + ".");
            return;
        }
        root = drives[0].Name;
        bank = PakFiles.Identify(root);
        bool reading = bank == PakFiles.Backup;
        status.Text = root + (reading ? "   Backup mode" : "   Restore mode   /   " + PakFiles.Name(bank));
        details.Text = expected != null ? "Pending verification for " + PakFiles.Name(pending) +
            ". Use backup mode on the same Pico, then click Verify restore." :
            reading ? "Save all 40 packs to a new folder with SHA-256 checksums. Each copy is checked after writing." :
            "Choose a 32 KiB MPK. The destination is set on the Pico. You will review the destination and save a local copy of the current pack before writing.";
        backup.Enabled = reading;
        restore.Enabled = !reading && expected == null;
        verify.Enabled = reading && expected != null;
    }

    string Folder(string prompt)
    {
        UseWaitCursor = false;
        using (FolderBrowserDialog picker = new FolderBrowserDialog { Description = prompt })
        {
            if (picker.ShowDialog(this) != DialogResult.OK) return null;
            string path = picker.SelectedPath;
            PakFiles.Require(new DriveInfo(Path.GetPathRoot(path)).DriveType == DriveType.Fixed,
                             "Choose a folder on a local fixed drive.");
            for (DirectoryInfo dir = new DirectoryInfo(path); dir != null; dir = dir.Parent)
                PakFiles.Require((dir.Attributes & FileAttributes.ReparsePoint) == 0,
                                 "Choose a local folder without junctions or symbolic links.");
            return path;
        }
    }

    void CheckDrive()
    {
        PakFiles.Require(PakFiles.Identify(root) == bank, "Drive or mode changed. Refresh the drive.");
    }

    void BackupAll()
    {
        string parent = Folder("Choose where to save a new folder containing all 40 packs.");
        if (parent == null) return;
        UseWaitCursor = true;
        CheckDrive();
        string folder = PakFiles.Save(parent, "CPAK2040", 0, PakFiles.Count,
            i => PakFiles.Read(Path.Combine(root, PakFiles.Name(i))));
        CheckDrive();
        MessageBox.Show(this, "Verified 40 backup files in\n" + folder, Text);
    }

    void RestoreOne()
    {
        UseWaitCursor = false;
        using (OpenFileDialog picker = new OpenFileDialog { Filter = "Controller Pak (*.MPK)|*.mpk",
                                                            Title = "Select the replacement image" })
        {
            if (picker.ShowDialog(this) != DialogResult.OK) return;
            PakFiles.Require(Path.GetExtension(picker.FileName).Equals(".mpk", StringComparison.OrdinalIgnoreCase)
                && !Path.GetPathRoot(picker.FileName).Equals(root, StringComparison.OrdinalIgnoreCase),
                "Choose an MPK stored off the Pico.");
            byte[] next = PakFiles.Read(picker.FileName);
            CheckDrive();
            byte[] old = PakFiles.Read(Path.Combine(root, "MEMPAK.MPK"));
            PakFiles.Require(!old.SequenceEqual(next), "The selected pack already matches that file.");
            string parent = Folder("Choose a local folder for the automatic pre-restore backup.");
            if (parent == null) return;
            string name = PakFiles.Name(bank);
            string folder = PakFiles.Save(parent, "Before-restore", bank, 1, i => old);
            string prompt = "Replace " + name + " on " + root + "?\n\nSource: " + picker.FileName +
                "\nSHA-256: " + PakFiles.Hash(next) + "\n\nVerified original saved in\n" + folder +
                "\n\nThis overwrites the selected pack. Keep the Pico connected until it restarts.";
            if (MessageBox.Show(this, prompt, "Confirm restore to " + name, MessageBoxButtons.YesNo,
                MessageBoxIcon.Warning, MessageBoxDefaultButton.Button2) != DialogResult.Yes) return;
            CheckDrive();
            pending = bank;
            expected = next;
            DisableActions();
            PakFiles.Restore(root, bank, old, next, folder, PakFiles.CheckHandle);
            status.Text = "Write sent   /   Verification pending";
            details.Text = "Keep this window open. After the Pico restarts, enter backup mode with one long hold. Click Refresh drive, then Verify restore.";
        }
    }

    void Verify()
    {
        CheckDrive();
        string name = PakFiles.Name(pending);
        byte[] actual = PakFiles.Read(Path.Combine(root, name));
        PakFiles.Require(expected.SequenceEqual(actual), "Readback mismatch for " + name +
            ". Keep the safety backup and investigate before another restore.");
        expected = null;
        verify.Enabled = false;
        details.Text = "Verified " + name + " byte for byte.\r\nSHA-256: " + PakFiles.Hash(actual);
    }
}
