using System;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Windows.Forms;
using NuanNuanShape;

internal static class DraftProtectionTests
{
    private const BindingFlags Hidden = BindingFlags.NonPublic | BindingFlags.Instance;
    private static T Field<T>(object owner, string name)
    {
        return (T)owner.GetType().GetField(name, Hidden).GetValue(owner);
    }

    private static void Require(bool ok, string message)
    {
        if (!ok) throw new InvalidOperationException("Draft protection " + message);
    }

    internal static void Run(string fixtures)
    {
        string root = Directory.CreateDirectory(Path.Combine(fixtures, "pages-" + Guid.NewGuid().ToString("N"))).FullName;
        using (var face = new FacePage(root, new FaceTemplateStore(Path.Combine(root, "templates.json")))) {
            face.ChooseTemplateFixture();
            FaceImport draft = face.Draft;
            face.PasteRecord("0x" + draft.Model);
            Require(face.StatusText.Contains("复制采集记录"), "ID-only guidance");
            foreach (string invalid in new[] { "", "model=123", new string('x', FaceImport.TextLimit + 1) }) {
                face.PasteRecord(invalid);
                Require(face.Draft == draft && face.ShowsFixture(draft.Model, true), "bad paste changed template draft");
            }
            face.LoadSelection(new Person { Key = "0x" + draft.Model });
            Require(face.Draft == draft && face.ShowsFixture(draft.Model, true), "incomplete capture replaced draft");
            face.PasteRecord(BuiltInFaceTemplates.All[1].Config);
            Require(face.ShowsFixture("A91C77914AB32D95", false), "valid paste");
        }

        string file = Path.Combine(root, ShapeProtocol.FileName);
        string library = Path.Combine(root, "presets.txt");
        var personal = new PresetStore(library);
        var values = new int?[16];
        values[0] = 7;
        personal.Save(personal.Read(), "personal", new ShapeValues(true, values), false);
        byte[] before = File.ReadAllBytes(library);
        using (var form = new MainForm(new ShapeStore(file), personal, root)) {
            var session = Field<ShapeEditSession>(form, "session");
            var timer = Field<Timer>(form, "previewTimer");
            var preview = Field<CheckBox>(form, "preview");
            typeof(MainForm).GetMethod("EditField", Hidden).Invoke(form, new object[] { 0, 1 });
            Require(timer.Enabled && preview.Checked, "manual editing queues preview");
            form.ResetDraft((prompt, focus) => {
                Require(!timer.Enabled && prompt.Contains("预设库") && focus == MessageBoxDefaultButton.Button2,
                    "reset must pause preview and default to No");
                return DialogResult.No;
            });
            Require(session.Get(0) == 1 && timer.Enabled && !File.Exists(file), "cancel reset");
            form.LoadPreset();
            Require(session.Get(0) == 7 && !timer.Enabled && !preview.Checked && !File.Exists(file), "personal draft only");
            session.Apply();
            byte[] saved = File.ReadAllBytes(file);
            preview.Checked = true;
            form.ResetDraft((prompt, focus) => DialogResult.Yes);
            Require(session.Get(0) == null && !timer.Enabled && !preview.Checked && session.HasChanges &&
                saved.SequenceEqual(File.ReadAllBytes(file)), "reset draft only");
            session.Apply();
            session.Undo();
            Require(saved.SequenceEqual(File.ReadAllBytes(file)) && before.SequenceEqual(File.ReadAllBytes(library)),
                "reset undo or preset protection");
        }

        PalettePage palette = null;
        using (palette = new PalettePage(root, (action, preset, token) => {
            Require(Field<PalettePresetCard[]>(palette, "cards").All(c => !c.Enabled), "palette changes during request");
            return new PaletteState { ok = true, supported = true, role = PaletteBridge.StudioRole,
                canApply = true, preset = "light", isDefault = true, token = new string('A', 64) };
        })) {
            palette.RefreshState();
            palette.WaitFixture();
            Require(Field<PalettePresetCard[]>(palette, "cards").All(c => c.Enabled), "palette did not unlock");
        }

        Console.WriteLine("PASS capture, paste, personal shape, reset/undo and palette request");
    }
}
