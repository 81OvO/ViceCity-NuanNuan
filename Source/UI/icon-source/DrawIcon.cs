using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.IO;
using System.Runtime.InteropServices;
using System.Globalization;

// Original vector artwork in a 256 x 256 design space.
static class DrawIcon
{
    static Color C(string hex) { return ColorTranslator.FromHtml("#" + hex); }
    static float Number(string[] tokens,ref int i) { return float.Parse(tokens[i++],CultureInfo.InvariantCulture); }
    static GraphicsPath PathOf(string commands)
    {
        GraphicsPath p = new GraphicsPath(FillMode.Winding);
        string[] a = commands.Split(new[]{' '}, StringSplitOptions.RemoveEmptyEntries);
        float x = 0, y = 0;
        for(int i = 0;i < a.Length;) {
            string op = a[i++];
            if(op == "Z") { p.CloseFigure(); continue; }
            float u=Number(a,ref i),v=Number(a,ref i);
            if(op=="M") p.StartFigure();
            else if(op=="L") p.AddLine(x,y,u,v);
            else if(op=="C") {
                float m=Number(a,ref i), n=Number(a,ref i), e=Number(a,ref i), f=Number(a,ref i);
                p.AddBezier(x,y,u,v,m,n,e,f); u=e; v=f;
            } else throw new ArgumentException(op);
            x=u; y=v;
        }
        return p;
    }
    static void Fill(Graphics g, string hex, string path) {
        using(GraphicsPath p=PathOf(path))
        using(Brush b=new SolidBrush(C(hex))) g.FillPath(b,p);
    }
    static LinearGradientBrush Gradient(float top,float bottom,params string[] hex) {
        ColorBlend ramp=new ColorBlend(hex.Length);
        for(int i=0;i<hex.Length;i++) { ramp.Colors[i]=C(hex[i]); ramp.Positions[i]=i/(hex.Length-1f); }
        LinearGradientBrush b=new LinearGradientBrush(new PointF(0,top),new PointF(0,bottom),Color.White,Color.Black);
        b.InterpolationColors=ramp; b.WrapMode=WrapMode.TileFlipY;
        return b;
    }
    static void Star(Graphics g,float x,float y,float r) {
        GraphicsState s=g.Save();
        g.TranslateTransform(x,y); g.ScaleTransform(r/10f,r/10f);
        Fill(g,"FFF7DF","M 0 -12 C 1 -3 2 -2 10 0 C 2 1 1 3 0 12 C -1 3 -2 1 -10 0 C -2 -2 -1 -3 0 -12 Z");
        g.Restore(s);
    }
    static void Palm(Graphics g, bool small)
    {
        const string ink="261346";
        Fill(g,ink,small
           ? "M 21 232 C 55 196 77 144 86 82 L 100 82 C 95 147 83 197 59 236 Z"
           : "M 32 225 C 61 192 80 142 88 81 L 96 81 C 93 144 80 195 57 231 Z");
        if(!small) Fill(g,"673067","M 85 143 C 79 168 71 187 59 208 C 71 196 82 166 85 143 Z");
        // A compact crown is used at taskbar and caption sizes.
        if(small) {
            Fill(g,ink,"M 91 87 C 53 80 41 88 15 119 C 19 78 46 57 91 74 C 76 54 49 53 26 57 C 44 33 84 30 96 68 C 100 35 133 23 166 38 C 138 41 120 60 109 74 C 133 62 165 74 174 108 C 144 89 126 90 103 87 C 126 102 135 126 122 151 C 117 127 106 112 92 100 C 73 107 58 123 47 146 C 45 116 59 91 91 87 Z");
            return;
        }
        Fill(g,ink,"M 91 83 C 74 60 52 54 24 60 C 36 45 54 40 70 46 L 65 40 C 81 45 92 57 96 76 L 94 86 Z");
        Fill(g,ink,"M 90 79 C 89 43 119 20 159 34 C 144 35 134 39 126 46 L 127 40 L 119 51 L 113 56 L 114 50 L 107 63 L 97 84 Z");
        Fill(g,ink,"M 94 78 C 120 50 162 61 181 104 C 171 98 161 93 151 89 L 144 80 L 146 88 L 133 85 L 126 75 L 128 84 L 116 82 L 111 75 L 112 82 L 95 86 Z");
        Fill(g,ink,"M 94 81 C 128 84 143 116 126 152 C 125 139 122 128 118 121 L 119 111 L 115 117 L 110 110 L 110 100 L 107 106 L 90 89 Z");
        Fill(g,ink,"M 92 83 C 61 77 39 111 48 148 C 52 136 58 125 65 119 L 65 108 L 68 115 L 77 107 L 77 99 L 80 104 L 96 88 Z");
        Fill(g,ink,"M 95 85 C 72 54 27 64 14 119 C 23 109 31 103 41 99 L 47 89 L 46 97 L 59 92 L 67 82 L 65 90 L 78 87 L 83 81 L 82 87 L 94 89 Z");
        using(Brush solid=new SolidBrush(C(ink))) g.FillEllipse(solid,81,73,20,22);
    }
    static void Draw(Graphics g,int width,int size)
    {
        bool small=size<=32;
        g.Clear(Color.Transparent); g.SmoothingMode=SmoothingMode.AntiAlias;
        g.PixelOffsetMode=PixelOffsetMode.Half;
        g.ScaleTransform(width/256f,width/256f);
        using(GraphicsPath frame=PathOf("M 69 6 L 187 6 C 229 6 250 27 250 69 L 250 187 C 250 229 229 250 187 250 L 69 250 C 27 250 6 229 6 187 L 6 69 C 6 27 27 6 69 6 Z")) {
            GraphicsState clip=g.Save();
            g.SetClip(frame);
            using(Brush b=Gradient(4,161,"7634CD","C849D6","FF679F","FFB16F")) g.FillRectangle(b,0,0,256,256);
            if(!small) {
                Star(g,202,51,11); Star(g,183,31,4); Star(g,223,74,4);
                Fill(g,"FFBAD0","M 186 108 C 202 106 222 105 248 108 C 226 110 207 111 186 108 Z");
                Fill(g,"FFB3AD","M 21 128 C 48 124 76 125 102 128 C 78 129 40 131 21 128 Z");
            } else Star(g,205,50,16);
            using(Brush b=Gradient(78,163,"FFFEE0","FFF0AF","FFCE78"))
                g.FillEllipse(b,small ? 103:107,small ? 76:80,small ? 115:107,small ? 115:107);
            if(!small) {
                Fill(g,"FF9D88","M 90 145 L 149 146 L 90 149 Z M 184 134 L 245 132 L 245 136 Z");
                Fill(g,"97459C","M 169 160 C 199 158 210 149 220 150 C 235 151 238 140 258 139 L 260 167 L 167 166 Z");
            }
            using(Brush b=Gradient(155,253,"F65394","933DD0","37207E")) g.FillRectangle(b,0,158,256,98);
            Fill(g,"FFDF94","M 106 158 L 217 158 L 185 164 L 199 167 L 138 171 L 150 166 Z");
            Fill(g,"FFBC95","M 116 178 L 184 174 L 166 180 L 190 182 L 142 185 Z");
            if(!small) {
                Fill(g,"FF94B1","M 139 193 L 177 189 L 163 194 L 170 196 L 147 198 Z M 138 207 L 160 203 L 153 208 Z");
                Fill(g,"F18CE0","M 75 169 L 114 167 L 109 170 Z M 184 202 L 240 197 L 207 203 Z M 87 190 L 124 187 L 117 191 Z");
                Fill(g,"FED3C0","M 2 158 L 147 158 L 103 161 L 2 162 Z M 184 158 L 257 158 L 257 160 Z");
            }
            Fill(g,"552695","M 75 244 C 151 227 190 195 257 209 L 257 256 L 68 258 Z");
            Fill(g,"261346","M 0 190 C 46 193 69 210 105 220 C 158 237 194 237 256 222 L 256 256 L 0 260 Z");
            Palm(g,small);
            g.Restore(clip);
            using(Brush b=Gradient(5,251,"FFD1F3","F882D5","9A61EA"))
            using(Pen rim=new Pen(b,small ? 5f:2.7f)) g.DrawPath(rim,frame);
        }
    }
    // Average in premultiplied space so transparent corners have no dark matte.
    static Bitmap Render(int size)
    {
        int scale=size>=512 ? 2 : size>=128 ? 4 : 8;
        int w=size*scale;
        using(Bitmap src=new Bitmap(w,w,PixelFormat.Format32bppPArgb)) {
            using(Graphics g=Graphics.FromImage(src)) Draw(g,w,size);
            BitmapData locked=src.LockBits(new Rectangle(0,0,w,w),ImageLockMode.ReadOnly,src.PixelFormat);
            byte[] raw=new byte[w*w*4]; Marshal.Copy(locked.Scan0,raw,0,raw.Length); src.UnlockBits(locked);
            Bitmap dst=new Bitmap(size,size,PixelFormat.Format32bppArgb);
            byte[] pixels=new byte[4*size*size];
            for(int y=0;y<size;y++) for(int x=0;x<size;x++) {
                int b=0,g=0,r=0,a=0;
                for(int j=0;j<scale;j++) for(int i=0;i<scale;i++) {
                    int t=((y*scale+j)*w+x*scale+i)*4;
                    b+=raw[t]; g+=raw[t+1]; r+=raw[t+2]; a+=raw[t+3];
                }
                if(a==0) continue;
                int k=4*(y*size+x);
                pixels[k]=(byte)Math.Min(255,(b*255+a/2)/a);
                pixels[k+1]=(byte)Math.Min(255,(g*255+a/2)/a);
                pixels[k+2]=(byte)Math.Min(255,(r*255+a/2)/a);
                pixels[k+3]=(byte)((a+scale*scale/2)/(scale*scale));
            }
            locked=dst.LockBits(new Rectangle(0,0,size,size),ImageLockMode.WriteOnly,dst.PixelFormat);
            Marshal.Copy(pixels,0,locked.Scan0,pixels.Length); dst.UnlockBits(locked); return dst;
        }
    }
    static byte[] Frame(Bitmap img) {
        using(MemoryStream ms=new MemoryStream()) {
            if(img.Width==256) img.Save(ms,ImageFormat.Png);
            else using(BinaryWriter w=new BinaryWriter(ms)) {
                int n=img.Width, stride=((n+31)/32)*4;
                w.Write(40); w.Write(n); w.Write(2*n); w.Write((ushort)1); w.Write((ushort)32);
                w.Write(0); w.Write(n*n*4); for(int i=0;i<4;i++) w.Write(0);
                byte[] mask=new byte[stride*n];
                for(int y=0;y<n;y++) for(int x=0;x<n;x++) {
                    Color p=img.GetPixel(x,n-1-y);
                    w.Write(p.ToArgb());
                    if(p.A==0) mask[y*stride+x/8]|=(byte)(128>>(x%8));
                }
                w.Write(mask);
            }
            return ms.ToArray();
        }
    }
    public static void Main(string[] args) {
        int[] sizes={16,20,24,32,40,48,64,96,128,256};
        string dir=args[0];
        string file=Path.Combine(dir,"NuanNuan.ico");
        using(Bitmap preview=Render(768)) preview.Save(Path.Combine(dir,"NuanNuan.png"),ImageFormat.Png);
        using(BinaryWriter w=new BinaryWriter(File.Create(file))) {
            w.Write((ushort)0); w.Write((ushort)1); w.Write((ushort)sizes.Length);
            int offset=6+16*sizes.Length;
            byte[][] frames=new byte[sizes.Length][];
            for(int i=0;i<sizes.Length;i++) using(Bitmap img=Render(sizes[i])) {
                int n=sizes[i];
                frames[i]=Frame(img);
                w.Write((byte)n); w.Write((byte)n); w.Write((ushort)0); w.Write((ushort)1); w.Write((ushort)32);
                w.Write(frames[i].Length); w.Write(offset); offset+=frames[i].Length;
            }
            foreach(byte[] frame in frames) w.Write(frame);
        }
        using(Bitmap strip=new Bitmap(760,276))
        using(Graphics g=Graphics.FromImage(strip)) {
            g.Clear(C("FFF5FA"));
            g.FillRectangle(Brushes.Black,0,138,760,138);
            int x=12;
            // Framework Icon.Size treats the ICO 256-byte dimension marker as zero.
            foreach(int n in sizes) if(n<=128) using(Icon icon=new Icon(file,n,n)) {
                if(icon.Width!=n || icon.Height!=n) throw new InvalidDataException("Missing icon frame");
                g.DrawIconUnstretched(icon,new Rectangle(x,(138-n)/2,n,n));
                g.DrawIconUnstretched(icon,new Rectangle(x,138+(138-n)/2,n,n));
                x+=n+29;
            }
            strip.Save(Path.Combine(dir,"sizes.png"),ImageFormat.Png);
        }
    }
}
