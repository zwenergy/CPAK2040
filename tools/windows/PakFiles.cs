using System;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using Microsoft.Win32.SafeHandles;

internal static class PakFiles
{
    internal const int Size = 32768, Count = 40, Backup = -1;

    internal static void Require(bool ok, string message)
    {
        if (!ok) throw new InvalidDataException(message);
    }

    internal static string Name(int bank)
    {
        Require(bank >= 0 && bank < Count, "Invalid pack number.");
        return String.Format("F{0:00}P{1:00}.MPK", bank / 8 + 1, bank % 8 + 1);
    }

    internal static int Decode(uint serial)
    {
        if (serial == 0x2040) return Backup;
        Require(serial >= 0x4000 && serial < 0x4000 + Count, "Unknown CPAK2040 firmware or volume serial.");
        return (int)serial - 0x4000;
    }

    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)]
    static extern bool GetVolumeInformation(string root, StringBuilder label, int capacity,
        out uint serial, out uint maxComponent, out uint flags, StringBuilder format, int formatCapacity);

    [StructLayout(LayoutKind.Sequential)]
    struct FileInfoNative
    {
        public uint attributes, createdLow, createdHigh, accessLow, accessHigh, writeLow, writeHigh;
        public uint serial, sizeHigh, sizeLow, links, indexHigh, indexLow;
    }

    [DllImport("kernel32.dll")]
    static extern bool GetFileInformationByHandle(SafeFileHandle handle, out FileInfoNative info);

    internal static int Identify(string root)
    {
        DriveInfo d = new DriveInfo(root);
        uint serial, max, flags;
        StringBuilder label = new StringBuilder(64), format = new StringBuilder(32);
        Require(d.DriveType == DriveType.Removable && d.IsReady && d.TotalSize == Count * Size,
                "Expected a mounted 40-pack removable drive.");
        Require(GetVolumeInformation(root, label, label.Capacity, out serial, out max, out flags,
                                     format, format.Capacity), "Cannot read volume identity.");
        Require(label.ToString() == "CPAK2040" && format.ToString() == "FAT", "Unexpected volume.");
        int bank = Decode(serial);
        if (bank != Backup)
            Require((flags & 0x80000) == 0, "Windows reports write protection. Re-enter restore mode.");
        string[] files = Directory.GetFiles(root, "*.MPK");
        Require(files.Length == (bank == Backup ? Count : 1), "Unexpected MPK file count.");
        foreach (string path in files)
            Require(new FileInfo(path).Length == Size, "Incorrect MPK size on device.");
        if (bank == Backup)
            for (int i = 0; i < Count; i++)
                Require(File.Exists(Path.Combine(root, Name(i))), "Missing " + Name(i));
        else Require(File.Exists(Path.Combine(root, "MEMPAK.MPK")), "Missing MEMPAK.MPK.");
        return bank;
    }

    internal static void CheckHandle(FileStream file, int bank)
    {
        FileInfoNative info;
        Require(GetFileInformationByHandle(file.SafeFileHandle, out info) &&
                Decode(info.serial) == bank, "The open file is on a different volume.");
    }

    internal static string Hash(byte[] bytes)
    {
        using (SHA256 sha = SHA256.Create())
            return BitConverter.ToString(sha.ComputeHash(bytes)).Replace("-", "");
    }

    static byte[] Read(FileStream stream)
    {
        Require(stream.Length == Size, "An MPK must be exactly 32,768 bytes.");
        byte[] bytes = new byte[Size];
        int offset = 0;
        while (offset < Size)
        {
            int n = stream.Read(bytes, offset, Size - offset);
            if (n == 0) throw new EndOfStreamException();
            offset += n;
        }
        return bytes;
    }

    internal static byte[] Read(string path)
    {
        using (FileStream file = File.OpenRead(path)) return Read(file);
    }

    internal static string Save(string parent, string prefix, int first, int count, Func<int, byte[]> load)
    {
        string folder = Path.Combine(parent, prefix + "-" + DateTime.Now.ToString("yyyyMMdd-HHmmss")
            + "-" + Guid.NewGuid().ToString("N").Substring(0, 6));
        Directory.CreateDirectory(folder);
        StringBuilder manifest = new StringBuilder();
        for (int i = first; i < first + count; i++)
        {
            byte[] bytes = load(i);
            Require(bytes.Length == Size, "Incomplete source image.");
            string path = Path.Combine(folder, Name(i));
            using (FileStream file = File.Open(path, FileMode.CreateNew, FileAccess.Write, FileShare.None))
            {
                file.Write(bytes, 0, Size);
                file.Flush(true);
            }
            Require(Read(path).SequenceEqual(bytes), "Backup readback failed for " + Name(i));
            manifest.AppendLine(Hash(bytes) + "  " + Name(i));
        }
        File.WriteAllText(Path.Combine(folder, "SHA256SUMS.txt"), manifest.ToString(), Encoding.ASCII);
        return folder;
    }

    internal static void Restore(string root, int bank, byte[] original, byte[] replacement,
                                 string backup, Action<FileStream, int> check)
    {
        Require(replacement.Length == Size && !original.SequenceEqual(replacement),
                "Invalid size or identical image.");
        Require(Read(Path.Combine(backup, Name(bank))).SequenceEqual(original), "Safety backup changed.");
        using (FileStream file = File.Open(Path.Combine(root, "MEMPAK.MPK"), FileMode.Open,
                                           FileAccess.ReadWrite, FileShare.None))
        {
            check(file, bank);
            Require(Read(file).SequenceEqual(original), "Pack changed since confirmation. Stopped.");
            file.Position = 0;
            file.Write(replacement, 0, Size);
            file.Flush(true);
        }
    }
}
