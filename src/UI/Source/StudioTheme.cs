using System;
using System.Drawing;
using System.Windows.Forms;

internal static class StudioTheme
{
    internal static readonly Color Ink = Color.FromArgb(53, 33, 72);
    internal static readonly Color Muted = Color.FromArgb(108, 86, 119);
    internal static readonly Color Accent = Color.FromArgb(144, 41, 117);
    internal static readonly Color Canvas = Color.FromArgb(248, 244, 251);
    internal static readonly Color Line = Color.FromArgb(218, 201, 227);
    internal static readonly Color Tint = Color.FromArgb(254, 232, 243);
    private static readonly float scale = GetScale();

    private static float GetScale()
    {
        using (Graphics graphics = Graphics.FromHwnd(IntPtr.Zero)) return graphics.DpiX / 96F;
    }

    internal static int Px(int value) { return (int)Math.Round(value * scale); }
    internal static Padding Pad(int all) { return new Padding(Px(all)); }
    internal static Padding Pad(int left, int top, int right, int bottom)
    {
        return new Padding(Px(left), Px(top), Px(right), Px(bottom));
    }

    internal static void Apply(Control root)
    {
        if (root.ForeColor == SystemColors.ControlText || root.ForeColor == SystemColors.WindowText)
            root.ForeColor = Ink;
        var button = root as Button;
        if (button != null) {
            button.FlatStyle = FlatStyle.Flat;
            button.UseVisualStyleBackColor = false;
            button.FlatAppearance.BorderSize = 1;
            bool primary = Object.Equals(button.Tag, "primary");
            button.FlatAppearance.MouseOverBackColor = primary ? Color.FromArgb(173, 44, 128) : Tint;
            button.FlatAppearance.MouseDownBackColor = primary ? Color.FromArgb(102, 25, 100) : Color.FromArgb(245, 209, 231);
            button.EnabledChanged -= UpdateButton;
            button.EnabledChanged += UpdateButton;
            UpdateButton(button, EventArgs.Empty);
        }
        foreach (Control child in root.Controls) Apply(child);
    }

    private static void UpdateButton(object sender, EventArgs args)
    {
        Button button = (Button)sender;
        bool primary = Object.Equals(button.Tag, "primary") && button.Enabled;
        button.BackColor = primary ? Accent : button.Enabled ? Color.White : Canvas;
        button.ForeColor = primary ? Color.White : button.Enabled ? Ink : Color.FromArgb(127, 111, 139);
        button.FlatAppearance.BorderColor = primary ? Accent : button.Enabled ? Line : Color.FromArgb(235, 224, 241);
    }
}
