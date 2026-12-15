using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Windows.Forms;

// The generated backdrop belongs only to the window. Tabs sample the same
// bitmap for hover and focus, so repainting a button never redraws the coast.
internal sealed class SunsetHeader : Panel
{
    private readonly NuanNuanMark mark = new NuanNuanMark();
    private Bitmap backdrop;
    private int end;
    private bool wide, stacked;
    internal SunsetHeader()
    {
        DoubleBuffered = true;
        Dock = DockStyle.Top;
        Height = StudioTheme.Px(62);
        BackColor = Color.FromArgb(65, 30, 94);
        TabIndex = 0;
        Controls.Add(mark);
    }

    protected override void OnLayout(LayoutEventArgs e)
    {
        base.OnLayout(e);
        if (mark == null || ClientSize.Width == 0) return;
        int w = ClientSize.Width;
        wide = w >= StudioTheme.Px(850);
        stacked = w < StudioTheme.Px(590);
        bool compact = w < StudioTheme.Px(720);
        int h = StudioTheme.Px(stacked ? 84 : 62);
        if (Height != h) Height = h;
        int x = StudioTheme.Px(wide ? 202 : compact && !stacked ? 166 : 191);
        mark.SetBounds(0, 0, x, stacked ? StudioTheme.Px(43) : h);
        int[] widths = wide ? new[] { 87, 108, 99, 99, 99 } :
            compact ? new[] { 61, 80, 67, 67, 67 } : new[] { 71, 89, 79, 79, 79 };
        if (stacked) x = 0;
        int y = stacked ? mark.Bottom : 0;
        foreach (Control child in Controls) {
            if (!(child is PageSelector)) continue;
            int i = child.TabIndex;
            int width = stacked ? (w * (i + 1) / widths.Length - x) : StudioTheme.Px(widths[i]);
            child.SetBounds(x, y, width, h - y);
            x += width;
        }
        end = stacked ? mark.Right : x;
        if (backdrop != null) {
            backdrop.Dispose();
            backdrop = null;
        }
        Invalidate(true);
    }

    protected override void OnPaintBackground(PaintEventArgs e) { PaintBackdrop(e.Graphics, 0, 0); }

    internal void PaintBackdrop(Graphics g, int x, int y)
    {
        if (Width <= 0 || Height <= 0) return;
        if (backdrop == null || backdrop.Width != Width || backdrop.Height != Height) {
            if (backdrop != null) backdrop.Dispose();
            backdrop = new Bitmap(Width, Height);
            using (Graphics b = Graphics.FromImage(backdrop)) {
                b.Clear(BackColor);
                int skyHeight = stacked ? mark.Height : Height;
                if (skyHeight > 0) {
                    float scale = skyHeight / 62F;
                    b.ScaleTransform(scale, scale);
                    Coast.Draw(b, Width / scale, Math.Min(Width, end) / scale);
                }
            }
        }
        g.DrawImageUnscaled(backdrop, -x, -y);
    }

    internal void PaintTab(Graphics g, PageSelector tab, bool hover)
    {
        PaintBackdrop(g, tab.Left, tab.Top);
        g.SmoothingMode = SmoothingMode.AntiAlias;
        int h = StudioTheme.Px(34);
        Rectangle bounds = new Rectangle(StudioTheme.Px(2), (tab.Height - h) / 2, tab.Width - StudioTheme.Px(4), h);
        if ((tab.Checked || hover) && bounds.Width > h) {
            using (var path = new GraphicsPath())
            using (var ink = new SolidBrush(tab.Checked ? Color.FromArgb(255, 240, 248) : Color.FromArgb(42, 255, 245, 251))) {
                path.AddArc(bounds.X, bounds.Y, h, h, 90, 180);
                path.AddArc(bounds.Right - h, bounds.Y, h, h, 270, 180);
                path.CloseFigure();
                g.FillPath(ink, path);
            }
        }
        const TextFormatFlags flags = TextFormatFlags.NoPadding | TextFormatFlags.SingleLine |
            TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter;
        Rectangle label = tab.ClientRectangle;
        int width = TextRenderer.MeasureText(g, tab.Text, tab.Font, Size.Empty, flags).Width;
        if (wide) {
            int space = StudioTheme.Px(21);
            float scale = StudioTheme.Px(16) / 16F;
            var state = g.Save();
            g.TranslateTransform((tab.Width - width - space) / 2F, tab.Height / 2F - 8 * scale);
            g.ScaleTransform(scale, scale);
            DrawSymbol(g, tab.TabIndex, tab.Checked ? StudioTheme.Accent : Color.FromArgb(255, 207, 224));
            g.Restore(state);
            label.X += space;
            label.Width -= space;
        }
        TextRenderer.DrawText(g, tab.Text, tab.Font, label, tab.Checked ? Color.FromArgb(111, 27, 93) : Color.White, flags);
    }

    private static void DrawSymbol(Graphics g, int index, Color color)
    {
        using (var p = new Pen(color, 1.35F)) {
            p.StartCap = p.EndCap = LineCap.Round;
            p.LineJoin = LineJoin.Round;
            switch (index) {
            case 0:
                for (int n = 0; n < 4; n++) {
                    g.DrawLines(p, new[] { new PointF(2, 5), new PointF(2, 2), new PointF(5, 2) });
                    g.TranslateTransform(16, 0);
                    g.RotateTransform(90);
                }
                g.DrawEllipse(p, 5.25F, 5.25F, 5.5F, 5.5F);
                break;
            case 1:
                g.DrawEllipse(p, 2.4F, 1.2F, 11.2F, 13.6F);
                g.DrawLine(p, 5.7F, 6.2F, 5.7F, 7.2F);
                g.DrawLine(p, 10.3F, 6.2F, 10.3F, 7.2F);
                g.DrawArc(p, 5.5F, 8, 5, 3.6F, 21, 138);
                break;
            case 2:
                g.DrawPolygon(p, new[] {new PointF(2, 11), new PointF(5, 14), new PointF(14, 5), new PointF(11, 2)});
                g.DrawLine(p, 6, 7, 9, 10);
                g.DrawLine(p, 9, 4, 12, 7);
                g.DrawLine(p, 2, 11, 1, 15);
                g.DrawLine(p, 1, 15, 5, 14);
                break;
            case 3:
                g.DrawBezier(p, 3, 1.5F, 8, 7, 3, 9, 2.5F, 14);
                g.DrawBezier(p, 13, 1.5F, 8, 7, 13, 9, 13.5F, 14);
                g.DrawLine(p, 5, 6.5F, 11, 6.5F);
                g.DrawLine(p, 4.3F, 9.3F, 11.7F, 9.3F);
                break;
            case 4:
                g.DrawBezier(p, 8, 1, 6, 4, 2.5F, 7, 2.5F, 9.5F);
                g.DrawArc(p, 2.5F, 4, 11, 11, 0, 180);
                g.DrawBezier(p, 13.5F, 9.5F, 13.5F, 7, 10, 4, 8, 1);
                g.DrawArc(p, 5.2F, 6.7F, 5.6F, 5.6F, 88, 88);
                break;
            }
        }
    }

    protected override void Dispose(bool disposing)
    {
        if (disposing && backdrop != null) backdrop.Dispose();
        base.Dispose(disposing);
    }
}

internal sealed class NuanNuanMark : Label
{
    private readonly Bitmap image;
    internal NuanNuanMark()
    {
        Text = AccessibleName = NuanNuanWindow.Brand;
        AutoSize = false;
        Margin = Padding.Empty;
        Font = new Font("Microsoft YaHei UI", 12.5F, FontStyle.Bold);
        ForeColor = Color.White;
        int size = StudioTheme.Px(30);
        using (var icon = new Icon(NuanNuanWindow.Symbol, size, size)) image = icon.ToBitmap();
    }

    protected override void OnPaint(PaintEventArgs e)
    {
        ((SunsetHeader)Parent).PaintBackdrop(e.Graphics, Left, Top);
        const TextFormatFlags flags = TextFormatFlags.NoPadding | TextFormatFlags.SingleLine | TextFormatFlags.VerticalCenter;
        int width = TextRenderer.MeasureText(e.Graphics, Text, Font, Size.Empty, flags).Width;
        int size = StudioTheme.Px(30), gap = StudioTheme.Px(9), x = (Width - width - gap - size) / 2;
        if (x >= StudioTheme.Px(8)) {
            e.Graphics.DrawImage(image, x, (Height - size) / 2, size, size);
            x += size + gap;
        } else x = (Width - width) / 2;
        TextRenderer.DrawText(e.Graphics, Text, Font, new Rectangle(x, 0, Width - x, Height), ForeColor, flags);
        using (var pen = new Pen(Color.FromArgb(65, 255, 224, 235), StudioTheme.Px(1)))
            e.Graphics.DrawLine(pen, Width - StudioTheme.Px(5), Height / 3, Width - StudioTheme.Px(5), Height * 2 / 3);
    }

    protected override void Dispose(bool disposing)
    {
        if (disposing && image != null) image.Dispose();
        base.Dispose(disposing);
    }
}

internal static class Coast
{
    private static Color Rgb(int rgb) { return Color.FromArgb(unchecked((int)0xff000000) | rgb); }

    internal static void Draw(Graphics g, float w, float end)
    {
        g.SmoothingMode = SmoothingMode.AntiAlias;
        float space = w - end;
        float fadeEnd = space < 30 ? w : end;
        using (var left = new LinearGradientBrush(new RectangleF(-1, -1, fadeEnd + 2, 64),
            Rgb(0x391d61), Rgb(0x842c78), 0F)) g.FillRectangle(left, -1, -1, fadeEnd + 2, 64);
        if (space < 30) return;
        var saved = g.Save();
        g.TranslateTransform(end, 0);
        g.SetClip(new RectangleF(0, 0, space, 62));
        using (var sky = new LinearGradientBrush(new RectangleF(0,-1,space,64), Rgb(0xb854cd), Rgb(0xffbd82), 90F)) {
            sky.InterpolationColors = new ColorBlend {
                Colors = new[] { Rgb(0xb157cf), Rgb(0xf46cad), Rgb(0xffb583), Rgb(0xff98ae) },
                Positions = new[] {0F, .36F, .68F, 1F}
            };
            g.FillRectangle(sky, 0, 0, space + 1, 62);
        }
        float sun = space - Math.Min(112, space * .46F);
        using (var glow = new GraphicsPath()) {
            glow.AddEllipse(sun - 74, -12, 148, 95);
            using (var light = new PathGradientBrush(glow)) {
                light.CenterColor = Rgb(0xffcf8e);
                light.SurroundColors = new[] { Color.FromArgb(0, 255, 150, 124) };
                g.FillPath(light, glow);
            }
        }
        float radius = Math.Min(20, space * .15F);
        using (var disk = new LinearGradientBrush(new RectangleF(sun-radius,34-radius,2*radius,2*radius),
            Rgb(0xfff9d4), Rgb(0xffd18c), 90F)) g.FillEllipse(disk, sun-radius, 34-radius, 2*radius, 2*radius);
        using (var clouds = new SolidBrush(Color.FromArgb(150, 255, 222, 208))) {
            g.FillEllipse(clouds, sun - 59, 20, 36, 1);
            g.FillEllipse(clouds, sun - 44, 23, 30, .8F);
            g.FillEllipse(clouds, sun + 11, 26, 43, 1.2F);
            g.FillEllipse(clouds, sun + 36, 24, 16, .5F);
        }
        using (var rose = new SolidBrush(Rgb(0xffb28a))) {
            g.FillEllipse(rose, sun - 45, 33, 38, 1);
            g.FillEllipse(rose, sun + 6, 38, 34, .9F);
        }
        var stars = new Random(419);
        for (int i = 0; i < Math.Min(52, space / 13); i++) {
            float x = (float)stars.NextDouble() * space;
            float y = (float)stars.NextDouble() * 17 + 1;
            g.FillEllipse(Brushes.LavenderBlush, x, y, .8F, .8F);
        }
        Shine(g, sun - 16, 9, 2.4F);
        Shine(g, sun + 20, 16, 1.5F);
        if (space > 150) Shine(g, sun - 69, 15, 3.2F);
        using (var hills = new SolidBrush(Rgb(0xac538e))) {
            g.FillPolygon(hills, new[] { new PointF(0,29), new PointF(sun*.26F,32),
                new PointF(sun*.32F,37), new PointF(sun*.56F,39), new PointF(sun*.72F,43), new PointF(0,44) });
            g.FillPolygon(hills, new[] { new PointF(space,32), new PointF(space-25,36),
                new PointF(space-43,41), new PointF(sun+31,43), new PointF(space,44) });
        }
        using (var water = new LinearGradientBrush(new RectangleF(0,42,space,21), Rgb(0xee6b9e), Rgb(0x763d9d), 90F))
            g.FillRectangle(water, 0, 43, space + 1, 20);
        using (var ripples = new SolidBrush(Color.FromArgb(148,255,162,215)))
            for (int i = 0; i < 52; i++) {
                float x = (float)stars.NextDouble() * space;
                float y = (float)stars.NextDouble() * 17 + 44;
                g.FillEllipse(ripples, x, y, stars.Next(3, 21), (float)stars.NextDouble() + .2F);
            }
        for (int i = 0; i < 8; i++) {
            float length = radius * (2.7F - i * .29F);
            using (var gold = new SolidBrush(Color.FromArgb(255 - i * 19, 255, 223 - i * 8, 158 + i * 5)))
                g.FillEllipse(gold, sun - length / 2 + stars.Next(-3,4), 42.5F + i * 2.3F, length, 1.7F);
        }
        using (var land = new SolidBrush(Rgb(0x48236f))) {
            g.FillPolygon(land, new[] { new PointF(0,40), new PointF(sun*.19F,42), new PointF(sun*.36F,51),
                new PointF(sun*.62F,55), new PointF(sun*.74F,62), new PointF(0,62) });
        }
        // Feather the coast into the final tab, without placing any artwork under the lettering.
        float fade = Math.Max(8, Math.Min(sun - radius, space * .46F));
        using (var mask = new LinearGradientBrush(new RectangleF(-1,0,fade+2,62), Rgb(0x842c78), Color.FromArgb(0,132,44,120),0F))
            g.FillRectangle(mask, -1, 0, fade+1, 62);
        if (space > 190) Palm(g, sun - 80, 33, .59F, -1, Rgb(0x662774));
        if (space > 154) Palm(g, space - 15, 30, .63F, 1, Rgb(0x522461));
        Palm(g, space - Math.Min(48, space*.25F), 18, Math.Min(1.06F, space / 137), 1, Rgb(0x281445));
        using (var island = new GraphicsPath())
        using (var dark = new SolidBrush(Rgb(0x281445))) {
            island.AddBezier(space-123,64,space-69,61,space-47,47,space+1,50);
            island.AddLine(space+1,50,space+1,64);
            g.FillPath(dark, island);
        }
        g.Restore(saved);
    }

    private static void Shine(Graphics g, float x, float y, float s)
    {
        g.FillPolygon(Brushes.Cornsilk, new[] { new PointF(x, y-s*1.2F), new PointF(x+s*.2F, y-s*.2F),
            new PointF(x+s, y), new PointF(x+s*.2F,y+s*.2F), new PointF(x,y+s*1.2F),
            new PointF(x-s*.2F,y+s*.2F),new PointF(x-s,y),new PointF(x-s*.2F,y-s*.2F) });
    }

    private static void Palm(Graphics g, float x, float y, float size, int direction, Color color)
    {
        var state = g.Save();
        g.TranslateTransform(x, y);
        g.ScaleTransform(direction * size, size);
        using (var ink = new SolidBrush(color))
        using (var trunk = new GraphicsPath()) {
            trunk.AddBezier(-.6F, 0, .6F, 14, 3, 29, 9, 49);
            trunk.AddBezier(14, 49, 6, 29, 2.5F, 15, .8F, 0);
            g.FillPath(ink, trunk);
            Frond(g, ink, -1, -24, 16, 1);
            Frond(g, ink, 1, -31, 18, .82F);
            Frond(g, ink, -1, 7, 23, -1);
            Frond(g, ink, 1, 12, 19, -1);
            Frond(g, ink, -1, 43, 18, -1);
            Frond(g, ink, 1, 52, 16, -1);
        }
        g.Restore(state);
    }

    private static void Frond(Graphics g, Brush ink, int direction, float angle, float length, float lift)
    {
        var saved = g.Save();
        g.ScaleTransform(direction, 1);
        g.RotateTransform(angle);
        float width = length < 12 ? 3.6F : 6;
        var points = new PointF[27];
        for (int i = 0; i <= 13; i++) {
            float t = i / 13F;
            float arc = 4 * t * (1 - t);
            float top = t * lift - arc * width;
            points[i] = new PointF(length * t, top);
            if (i < 13) {
                float depth = (i == 4 || i == 9 ? .55F : i % 2 == 0 ? .9F : 1F);
                points[26-i] = new PointF(length*t + width*.24F*arc, top + depth*width*arc + 1-t);
            }
        }
        g.FillPolygon(ink, points);
        g.Restore(saved);
    }
}
