using System;
using System.IO;
using System.Linq;

internal static class PakFilesTests
{
    static void Reject(Action action)
    {
        try { action(); }
        catch (InvalidDataException) { return; }
        catch (FileNotFoundException) { return; }
        throw new Exception("Unsafe operation accepted.");
    }

    static void Main(string[] args)
    {
        if (args.Length == 1)
        {
            // Optional live check is read-only even on a real restore drive.
            int bank = PakFiles.Identify(args[0]);
            string name = bank == -1 ? PakFiles.Name(0) : "MEMPAK.MPK";
            using (FileStream f = File.OpenRead(Path.Combine(args[0], name)))
                PakFiles.CheckHandle(f, bank);
            Console.WriteLine("PASS physical drive identity and open handle, mode/index " + bank);
            return;
        }

        string temp = Path.Combine(Path.GetTempPath(), "CPAK-test-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(temp);
        try
        {
            var images = Enumerable.Range(0, 40).Select(i => Enumerable.Repeat((byte)i, 32768).ToArray()).ToArray();
            string folder = PakFiles.Save(temp, "test", 0, 40, i => images[i]);
            if (File.ReadAllLines(Path.Combine(folder,"SHA256SUMS.txt")).Length != 40) throw new Exception();
            if (PakFiles.Decode(0x2040) != -1) throw new Exception();
            Reject(() => PakFiles.Decode(0x4028));
            Reject(() => PakFiles.Decode(0x3fff));
            string path = Path.Combine(temp, "MEMPAK.MPK");
            Action<FileStream,int> simulated = (f, i) => {};
            Reject(() => PakFiles.Restore(temp, 0, images[0], images[1], folder, simulated));
            for (int i = 0; i < 40; ++i)
            {
                if (PakFiles.Decode((uint)(0x4000+i)) != i ||
                    PakFiles.Name(i) != String.Format("F{0:00}P{1:00}.MPK", i/8+1, i%8+1)) throw new Exception();
                byte[] original = images[i], next = images[(i+1)%40];
                File.WriteAllBytes(path, original);
                Reject(() => PakFiles.Restore(temp, i, original, original, folder, simulated));
                Reject(() => PakFiles.Restore(temp, i, original, new byte[32767], folder, simulated));
                Reject(() => PakFiles.Restore(temp, i, original, new byte[32769], folder, simulated));
                Reject(() => PakFiles.Restore(temp, i, original, next, folder,
                    (f, n) => { throw new InvalidDataException("Changed volume"); }));
                Reject(() => PakFiles.Restore(temp, i, next, original, folder, simulated));
                if (!PakFiles.Read(path).SequenceEqual(original)) throw new Exception();
                PakFiles.Restore(temp, i, original, next, folder, simulated);
                if (!PakFiles.Read(path).SequenceEqual(next)) throw new Exception();
                Reject(() => PakFiles.Restore(temp, i, original, next, folder, simulated));
            }
            Console.WriteLine("PASS 40 backups and simulated restores, invalid files, stale targets and identity checks");
        }
        finally { Directory.Delete(temp, true); }
    }
}
