param([Parameter(Mandatory)][string]$Pack)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.IO;

public static class SelectorSprites
{
    // Orthographic projection of the game's actual textured triangles.
    struct Vertex
    {
        public double x, y, z, u, v;
        public Vertex(BinaryReader reader, bool alice)
        {
            double a = reader.ReadSingle(), b = reader.ReadSingle(), c = reader.ReadSingle();
            u = reader.ReadSingle();
            v = reader.ReadSingle();
            double angle = alice ? -0.32 : 0.32;
            double scale = alice ? 12 : 9;
            x = 397 + scale * (a*Math.Cos(angle) + c*Math.Sin(angle));
            y = 214 - scale * (b - (alice ? 132 : 181));
            z = c*Math.Cos(angle) - a*Math.Sin(angle);
        }
    }

    static Bitmap Render(string folder, string actor)
    {
        bool alice = actor == "alice";
        var output = new Bitmap(794, 428);
        var depth = new double[794,428];
        using (var file = File.OpenRead(Path.Combine(folder, actor+".mesh")))
        using (var reader = new BinaryReader(file))
        while (file.Position < file.Length)
        {
            int tex = reader.ReadInt32(), count = reader.ReadInt32();
            using (var image = new Bitmap(Path.Combine(folder, actor+"_"+tex+".png")))
            for (int k=0; k<count; k+=3)
            {
                Vertex a = new Vertex(reader, alice), b = new Vertex(reader, alice), c = new Vertex(reader, alice);
                double det = (b.x-a.x)*(c.y-a.y) - (b.y-a.y)*(c.x-a.x);
                if (Math.Abs(det)<0.00001) continue;
                int left = Math.Max(0, (int)Math.Min(a.x, Math.Min(b.x,c.x)));
                int right = Math.Min(793, (int)Math.Max(a.x, Math.Max(b.x,c.x)));
                int top = Math.Max(0, (int)Math.Min(a.y, Math.Min(b.y,c.y)));
                int bottom = Math.Min(427, (int)Math.Max(a.y, Math.Max(b.y,c.y)));
                for (int y=top; y<=bottom; y++)
                for (int x=left; x<=right; x++)
                {
                    double f = ((x-a.x)*(c.y-a.y)-(y-a.y)*(c.x-a.x))/det;
                    double g = ((y-a.y)*(b.x-a.x)-(x-a.x)*(b.y-a.y))/det;
                    double h = 1-f-g;
                    if (f<0 || g<0 || h<0) continue;
                    double z = h*a.z+f*b.z+g*c.z+100;
                    if (z<depth[x,y]) continue;
                    double u = h*a.u+f*b.u+g*c.u, v = h*a.v+f*b.v+g*c.v;
                    var color = image.GetPixel((int)((u-Math.Floor(u))*image.Width),
                                               (int)((v-Math.Floor(v))*image.Height));
                    if (color.A<100) continue;
                    depth[x,y]=z;
                    output.SetPixel(x,y,Color.FromArgb(255,color));
                }
            }
        }
        output.Save(Path.Combine(folder, actor+"_model.png"), ImageFormat.Png);
        return output;
    }

    public static void Pack(string root)
    {
        string folder = Path.Combine(root, "selector");
        using (var atlas = new Bitmap(Path.Combine(folder, "cha_256.png")))
        using (var sheet = new Bitmap(768, 512))
        {
            for (int i = 0; i < 2; i++)
            using (var model = Render(folder, i == 0 ? "alice" : "hal_g"))
            using (var face = new Bitmap(Path.Combine(root, i == 0 ? "alice" : "hal_g", "portrait.png")))
            {
                int top = i * 256;
                using (var icon = new Bitmap(150, 150))
                {
                    using (var g = Graphics.FromImage(icon))
                    {
                        g.InterpolationMode = InterpolationMode.HighQualityBicubic;
                        g.DrawImage(model, new Rectangle(0, 0, 150, 150), 183, 0, 428, 428, GraphicsUnit.Pixel);
                    }
                    using (var file = File.Create(Path.Combine(folder, i == 0 ? "alice.rgba" : "hal_g.rgba")))
                    using (var writer = new BinaryWriter(file))
                    for (int y=0; y<150; y++)
                    for (int x=0; x<150; x++)
                    {
                        var pixel = icon.GetPixel(x, y);
                        writer.Write(pixel.R);
                        writer.Write(pixel.G);
                        writer.Write(pixel.B);
                        writer.Write(pixel.A);
                    }
                }
                using (var g = Graphics.FromImage(sheet))
                {
                    g.InterpolationMode = InterpolationMode.HighQualityBicubic;
                    g.FillRectangle(Brushes.DeepSkyBlue, 0, top, 99, 84);
                    var crop = i == 0 ? new Rectangle(285, 50, 535, 454) : new Rectangle(51, 0, 165, 140);
                    g.DrawImage(face, new Rectangle(0, top, 99, 84), crop, GraphicsUnit.Pixel);
                    g.DrawImage(model, new Rectangle(128, top, 397, 214));
                    g.DrawImage(model, new Rectangle(544, top, 177, 215), 221, 0, 352, 428, GraphicsUnit.Pixel);
                }
                int sx = i == 0 ? 1507 : 1243, sy = i == 0 ? 251 : 440;
                for (int y = 0; y < 84; y++)
                for (int x = 0; x < 99; x++)
                {
                    var mask = atlas.GetPixel(sx+x, sy+y);
                    var pixel = sheet.GetPixel(x, top+y);
                    if (i == 1 && pixel.R > 240 && pixel.G > 240 && pixel.B > 240)
                        pixel = Color.DeepSkyBlue;
                    sheet.SetPixel(x, top+y, Color.FromArgb(mask.A, pixel));
                }
            }
            sheet.Save(Path.Combine(folder, "sprites0.png"), ImageFormat.Png);
            for (int level = 1; level < 6; level++)
            using (var mip = new Bitmap(sheet, 768 >> level, 512 >> level))
                mip.Save(Path.Combine(folder, "sprites"+level+".png"), ImageFormat.Png);
        }
    }
}
'@
[SelectorSprites]::Pack($Pack)
