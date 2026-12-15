using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Text;

internal sealed class MakeupCatalogChoice
{
    internal readonly int Number;
    internal readonly uint Hash;
    internal readonly string Name;
    internal readonly string EnglishName;

    private MakeupCatalogChoice(int number, uint hash, string name, string englishName)
    {
        Number = number;
        Hash = hash;
        Name = name;
        EnglishName = englishName;
    }

    internal static MakeupCatalogChoice[] Load()
    {
        using (Stream resource = typeof(MakeupCatalogChoice).Assembly.GetManifestResourceStream("NuanNuan.LiveMakeupCatalog.tsv")) {
            if (resource == null) throw new InvalidDataException("未找到原生套妆目录。");
            using (var reader = new StreamReader(resource, Encoding.UTF8)) {
                var choices = new List<MakeupCatalogChoice>();
                var hashes = new HashSet<uint>();
                string line;
                while ((line = reader.ReadLine()) != null) {
                    string[] fields = line.Split('\t');
                    int number;
                    uint hash;
                    if (fields.Length != 4 || !int.TryParse(fields[0], NumberStyles.None, CultureInfo.InvariantCulture, out number) ||
                        number != choices.Count + 1 || fields[1].Length != 8 ||
                        !uint.TryParse(fields[1], NumberStyles.AllowHexSpecifier, CultureInfo.InvariantCulture, out hash) ||
                        hash == 0 || !hashes.Add(hash) || fields[2].Length == 0)
                        throw new InvalidDataException("原生套妆目录格式有误。");
                    choices.Add(new MakeupCatalogChoice(number, hash, fields[2], fields[3]));
                }
                if (choices.Count != 69) throw new InvalidDataException("原生套妆目录不完整。");
                return choices.ToArray();
            }
        }
    }

    public override string ToString()
    {
        return Number.ToString("D2", CultureInfo.InvariantCulture) + "  " + Name +
            (EnglishName.Length == 0 ? "  0x" + Hash.ToString("X8", CultureInfo.InvariantCulture) : "  ·  " + EnglishName);
    }
}
