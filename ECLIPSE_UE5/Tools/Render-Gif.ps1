# Docs/Evidence의 물리 로그(CSV)를 GIF로 그린다. 계산은 하지 않고 기록된 값만 표시한다.
# 0.25배속 구간의 중간 프레임만 이웃한 두 스텝 사이를 선형 보간한다.
$ErrorActionPreference = 'Stop'
$evidence = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\Docs\Evidence'))
$source = @'
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Drawing.Text;
using System.Globalization;
using System.IO;
using System.Runtime.InteropServices;

public class GifWriter : IDisposable
{
    readonly Stream s; readonly int w, h;
    public GifWriter(string path, int width, int height)
    {
        s = File.Create(path); w = width; h = height;
        Put("GIF89a"); U16(w); U16(h); s.WriteByte(0x70); s.WriteByte(0); s.WriteByte(0);
        s.WriteByte(0x21); s.WriteByte(0xFF); s.WriteByte(11); Put("NETSCAPE2.0"); s.WriteByte(3); s.WriteByte(1); U16(0); s.WriteByte(0);
    }
    void Put(string t) { foreach (char c in t) s.WriteByte((byte)c); }
    void U16(int v) { s.WriteByte((byte)v); s.WriteByte((byte)(v >> 8)); }

    public void Add(Bitmap b, int delay)
    {
        BitmapData d = b.LockBits(new Rectangle(0, 0, w, h), ImageLockMode.ReadOnly, PixelFormat.Format32bppRgb);
        int[] px = new int[w * h]; Marshal.Copy(d.Scan0, px, 0, px.Length); b.UnlockBits(d);
        // 채널당 5비트로 묶어 많이 쓰인 256색을 고른다
        int[] count = new int[32768]; int[] sample = new int[32768];
        for (int i = 0; i < px.Length; i++)
        {
            int p = px[i] & 0xFFFFFF; int k = ((p >> 9) & 0x7C00) | ((p >> 6) & 0x3E0) | ((p >> 3) & 0x1F);
            px[i] = k; if (count[k]++ == 0) sample[k] = p;
        }
        List<int> keys = new List<int>(); for (int k = 0; k < 32768; k++) if (count[k] > 0) keys.Add(k);
        keys.Sort(delegate(int a, int c) { return count[c].CompareTo(count[a]); });
        int n = Math.Min(256, keys.Count); byte[] map = new byte[32768];
        for (int i = 0; i < keys.Count; i++)
        {
            if (i < n) { map[keys[i]] = (byte)i; continue; }
            int q = sample[keys[i]], best = 0, bd = int.MaxValue;
            for (int j = 0; j < n; j++)
            {
                int c = sample[keys[j]]; int r = (q >> 16) - (c >> 16), g = ((q >> 8) & 255) - ((c >> 8) & 255), bl = (q & 255) - (c & 255);
                int e = r * r + g * g + bl * bl; if (e < bd) { bd = e; best = j; }
            }
            map[keys[i]] = (byte)best;
        }
        s.WriteByte(0x21); s.WriteByte(0xF9); s.WriteByte(4); s.WriteByte(4); U16(delay); s.WriteByte(0); s.WriteByte(0);
        s.WriteByte(0x2C); U16(0); U16(0); U16(w); U16(h); s.WriteByte(0x87);
        for (int i = 0; i < 256; i++) { int c = i < n ? sample[keys[i]] : 0; s.WriteByte((byte)(c >> 16)); s.WriteByte((byte)(c >> 8)); s.WriteByte((byte)c); }
        Lzw(px, map);
    }

    byte[] block = new byte[255]; int used; int bits, nbits;
    void Emit(int code, int size)
    {
        bits |= code << nbits; nbits += size;
        while (nbits >= 8) { Byte(bits & 255); bits >>= 8; nbits -= 8; }
    }
    void Byte(int v) { block[used++] = (byte)v; if (used == 255) Flush(); }
    void Flush() { if (used > 0) { s.WriteByte((byte)used); s.Write(block, 0, used); used = 0; } }
    void Lzw(int[] px, byte[] map)
    {
        s.WriteByte(8); used = bits = nbits = 0;
        int[] next = new int[4096 * 256]; int size = 9, free = 258;
        Emit(256, size); int cur = map[px[0]];
        for (int i = 1; i < px.Length; i++)
        {
            int c = map[px[i]], at = cur * 256 + c;
            if (next[at] != 0) { cur = next[at]; continue; }
            Emit(cur, size);
            if (free < 4096) { next[at] = free; if (free == (1 << size) && size < 12) size++; free++; }
            else { Emit(256, size); Array.Clear(next, 0, next.Length); size = 9; free = 258; }
            cur = c;
        }
        Emit(cur, size); Emit(257, size); if (nbits > 0) Byte(bits & 255); Flush(); s.WriteByte(0);
    }
    public void Dispose() { s.WriteByte(0x3B); s.Dispose(); }
}

public class Log
{
    readonly Dictionary<string, int> col = new Dictionary<string, int>();
    public readonly List<string[]> Rows = new List<string[]>();
    public Log(string path, string filterCol, string filter)
    {
        string[] l = File.ReadAllLines(path); string[] head = l[0].Split(',');
        for (int i = 0; i < head.Length; i++) col[head[i]] = i;
        for (int i = 1; i < l.Length; i++) { string[] r = l[i].Split(','); if (filterCol == null || r[col[filterCol]] == filter) Rows.Add(r); }
    }
    public string S(int i, string c) { return Rows[i][col[c]]; }
    public float F(int i, string c) { return float.Parse(S(i, c), CultureInfo.InvariantCulture); }
    public float L(float at, string c) { int i = (int)at; float f = at - i; return f < 1e-4f || i + 1 >= Rows.Count ? F(i, c) : F(i, c) * (1 - f) + F(i + 1, c) * f; }
}

public static class Render
{
    const int W = 960, H = 604;
    static readonly Color Navy = Color.FromArgb(16, 33, 58), Paper = Color.FromArgb(238, 243, 249), Blue = Color.FromArgb(20, 98, 240),
        Red = Color.FromArgb(214, 58, 52), Mint = Color.FromArgb(60, 220, 180), Ink = Color.FromArgb(28, 40, 60), Mute = Color.FromArgb(150, 170, 195);
    static Font Fn(float px, bool bold) { return new Font("Malgun Gothic", px, bold ? FontStyle.Bold : FontStyle.Regular, GraphicsUnit.Pixel); }
    static void T(Graphics g, string t, float x, float y, float px, Color c, bool bold, int align)
    {
        using (Font f = Fn(px, bold)) using (Brush b = new SolidBrush(c)) using (StringFormat sf = new StringFormat())
        { sf.Alignment = align == 0 ? StringAlignment.Near : align == 1 ? StringAlignment.Center : StringAlignment.Far; g.DrawString(t, f, b, x, y, sf); }
    }
    static void Fill(Graphics g, Color c, float x, float y, float w, float h) { using (Brush b = new SolidBrush(c)) g.FillRectangle(b, x, y, w, h); }
    static void Disc(Graphics g, Color c, float x, float y, float r, string t)
    { using (Brush b = new SolidBrush(c)) g.FillEllipse(b, x - r, y - r, 2 * r, 2 * r); T(g, t, x, y - 10, 14, Color.White, true, 1); }
    static void Pie(Graphics g, Color c, float x, float y, float r, float yaw, float half)
    {
        float a = (yaw - half) * 57.29578f, s = half * 2 * 57.29578f;
        using (Brush b = new SolidBrush(Color.FromArgb(46, c))) g.FillPie(b, x - r, y - r, 2 * r, 2 * r, a, s);
        using (Pen p = new Pen(Color.FromArgb(150, c), 1.5f)) g.DrawPie(p, x - r, y - r, 2 * r, 2 * r, a, s);
    }
    static Graphics Start(Bitmap b, string tag, string title, string right, string sub)
    {
        Graphics g = Graphics.FromImage(b); g.SmoothingMode = SmoothingMode.AntiAlias; g.TextRenderingHint = TextRenderingHint.AntiAliasGridFit;
        g.Clear(Paper); Fill(g, Navy, 0, 0, W, 84); T(g, tag, 26, 12, 13, Mint, true, 0); T(g, title, 24, 34, 26, Color.White, true, 0);
        T(g, right, W - 26, 16, 24, Color.White, true, 2); T(g, sub, W - 26, 50, 13, Mute, false, 2); return g;
    }
    static void Grid(Graphics g, RectangleF r, float x0, float y0, float step)
    {
        Fill(g, Color.White, r.X, r.Y, r.Width, r.Height); g.SetClip(r);
        using (Pen p = new Pen(Color.FromArgb(232, 238, 245)))
        {
            for (float x = x0 - (float)Math.Ceiling((x0 - r.X) / step) * step; x < r.Right; x += step) g.DrawLine(p, x, r.Y, x, r.Bottom);
            for (float y = y0 - (float)Math.Ceiling((y0 - r.Y) / step) * step; y < r.Bottom; y += step) g.DrawLine(p, r.X, y, r.Right, y);
        }
    }

    public static string Chase(string csv, string gif, string[] names)
    {
        Log l = new Log(csv, null, null); int frames = 0; const float S = 100;
        RectangleF v = new RectangleF(20, 100, 520, 484); float ox = 300, oy = 460;
        string verdict = "";
        using (GifWriter w = new GifWriter(gif, W, H)) using (Bitmap b = new Bitmap(W, H, PixelFormat.Format32bppRgb))
        for (int i = 0, seen = 0; i < l.Rows.Count; i += 3, frames++)
        {
            for (; seen <= i; seen++) if (l.S(seen, "event") != "") verdict = l.S(seen, "event").Split('#')[0] + string.Format(CultureInfo.InvariantCulture, "  {0:0.00} m", l.F(seen, "dist"));
            int ph = Math.Min(names.Length - 1, int.Parse(l.S(i, "phase")));
            using (Graphics g = Start(b, "ECLIPSE / 검증 A / 모의 입력", "휴대폰 이동과 워커의 추격", l.F(i, "t").ToString("0.00", CultureInfo.InvariantCulture) + " s", "Rapier 3D 네이티브 · 60 Hz · step " + l.S(i, "step")))
            {
                Grid(g, v, ox, oy, S / 2);
                Func<string, string, int, PointF> at = delegate(string x, string z, int k) { return new PointF(ox + l.F(k, z) * S, oy - l.F(k, x) * S); };
                PointF p = at("px", "pz", i), f = at("phx", "phz", i), z0 = at("zx", "zz", i);
                float up = -(float)Math.PI / 2;
                Pie(g, Blue, f.X, f.Y, 250, l.F(i, "camyaw") + up, 0.58f); Pie(g, Red, z0.X, z0.Y, 1.2f * S, l.F(i, "zyaw") + up, 0.78f);
                if (i > 3) for (int q = 0; q < 2; q++)
                {
                    List<PointF> path = new List<PointF>(); for (int k = 0; k <= i; k += 3) path.Add(q == 0 ? at("px", "pz", k) : at("zx", "zz", k));
                    using (Pen pen = new Pen(Color.FromArgb(150, q == 0 ? Blue : Red), 2.5f)) g.DrawLines(pen, path.ToArray());
                }
                using (Pen pen = new Pen(Color.FromArgb(120, Ink), 1.5f)) { pen.DashStyle = DashStyle.Dash; g.DrawLine(pen, p, z0); }
                Disc(g, Blue, p.X, p.Y, 0.28f * S, ""); Disc(g, Red, z0.X, z0.Y, 0.28f * S, "적");
                using (Brush m = new SolidBrush(Mint)) g.FillPolygon(m, new PointF[] { new PointF(f.X, f.Y - 8), new PointF(f.X + 8, f.Y), new PointF(f.X, f.Y + 8), new PointF(f.X - 8, f.Y) });
                T(g, "사람", p.X, p.Y + 29, 14, Blue, true, 1);
                if (l.S(i, "touch") == "1") using (Brush y = new SolidBrush(Color.Gold)) { PointF c = at("cx", "cz", i); g.FillEllipse(y, c.X - 5, c.Y - 5, 10, 10); }
                using (Pen pen = new Pen(Ink, 2)) g.DrawLine(pen, 40, 136, 40 + S, 136); T(g, "1 m", 40, 112, 13, Ink, true, 0);
                g.ResetClip();

                Fill(g, Navy, 556, 100, 384, 484); float X = 580, R = 916;
                T(g, string.Format("{0:00} / 07", ph + 1), X, 118, 14, Mint, true, 0); T(g, names[ph], X, 140, 25, Color.White, true, 0);
                T(g, "두 몸의 중심 거리", X, 196, 14, Mute, false, 0); T(g, l.F(i, "dist").ToString("0.00", CultureInfo.InvariantCulture) + " m", X - 3, 216, 36, Color.White, true, 0);
                T(g, "공격 한계 1.20 m", R, 234, 14, Color.FromArgb(240, 150, 145), true, 2);
                string[,] rows = { { "휴대폰과 몸 간격", l.F(i, "gap").ToString("0.00", CultureInfo.InvariantCulture) + " m" }, { "워커 상태", l.S(i, "state") }, { "시야 / 가림", (l.S(i, "inview") == "1" ? "보임" : "벗어남") + " / " + (l.S(i, "occluded") == "1" ? "가림" : "없음") }, { "마지막 판정", verdict == "" ? "-" : verdict }, { "HP", l.S(i, "hp") + " / 100" } };
                for (int k = 0; k < 5; k++) { T(g, rows[k, 0], X, 280 + k * 32, 15, Mute, false, 0); T(g, rows[k, 1], R, 280 + k * 32, 15, Color.White, true, 2); }
                int hp = int.Parse(l.S(i, "hp")); for (int k = 0; k < 10; k++) Fill(g, k * 10 < hp ? Mint : Color.FromArgb(52, 72, 100), X + k * 33.8f, 444, 30, 9);
                T(g, "◆ 휴대폰    ■ 카메라 시야", X, 480, 14, Mint, false, 0); T(g, "■ 공격 범위    ● 접촉점(노랑)", X, 504, 14, Color.FromArgb(240, 150, 145), false, 0);
                T(g, "PIE나 실기기 기록이 아닙니다.", X, 546, 13, Mute, false, 0);
            }
            w.Add(b, 5);
        }
        return "chase.gif " + frames + " frames";
    }

    public static string Contact(string csv, string gif)
    {
        Log[] ls = { new Log(csv, "case", "front"), new Log(csv, "case", "oblique") }; string[] nm = { "01  정면", "02  비스듬한 접근" }, off = { "경로 차이 0.00 m", "경로 차이 0.45 m" };
        int frames = 0, n = ls[0].Rows.Count; const float S = 105; int first = n;
        foreach (Log l in ls) for (int i = 0; i < l.Rows.Count; i++) if (l.F(i, "impulse") > 0) { first = Math.Min(first, i); break; }
        using (GifWriter w = new GifWriter(gif, W, H)) using (Bitmap b = new Bitmap(W, H, PixelFormat.Format32bppRgb))
        for (float at = 0; at < n - 1; frames++)
        {
            bool slow = at > first - 8 && at < first + 32;
            using (Graphics g = Start(b, "ECLIPSE / 검증 B / 충돌 전용 시험 모드", "정면 충돌과 비스듬한 충돌", ls[0].L(at, "t").ToString("0.00", CultureInfo.InvariantCulture) + " s", "Rapier 3D 네이티브 · 60 Hz"))
            {
                T(g, "각 75 kg · 반지름 0.28 m · 접근 속도 1.05 m/s · 접촉 후 좀비 입력 해제", 24, 98, 15, Ink, true, 0);
                T(g, slow ? "접촉 구간 × 0.25" : "일반 속도 × 1", W - 24, 98, 15, slow ? Red : Ink, true, 2);
                for (int k = 0; k < 2; k++)
                {
                    Log l = ls[k]; RectangleF v = new RectangleF(20 + k * 466, 136, 454, 384); Fill(g, Color.White, v.X, v.Y, v.Width, v.Height);
                    RectangleF a = new RectangleF(v.X, v.Y + 40, v.Width, 230); float ox = v.X + 205, oy = a.Y + 105;
                    Grid(g, a, ox, oy, S / 4); int i = (int)at;
                    float px = ox + l.L(at, "px") * S, py = oy + l.L(at, "pz") * S, zx = ox + l.L(at, "zx") * S, zy = oy + l.L(at, "zz") * S;
                    if (i > 1) for (int q = 0; q < 2; q++)
                    {
                        List<PointF> path = new List<PointF>(); for (int j = 0; j <= i; j++) path.Add(new PointF(ox + l.F(j, q == 0 ? "px" : "zx") * S, oy + l.F(j, q == 0 ? "pz" : "zz") * S));
                        using (Pen pen = new Pen(Color.FromArgb(120, q == 0 ? Blue : Red), 2.5f)) g.DrawLines(pen, path.ToArray());
                    }
                    Disc(g, Blue, px, py, 0.28f * S, "나"); Disc(g, Red, zx, zy, 0.28f * S, "적");
                    Arrow(g, Blue, px, py - 40, l.L(at, "pvx") * 55, l.L(at, "pvz") * 55); Arrow(g, Red, zx, zy + 40, l.L(at, "zvx") * 55, l.L(at, "zvz") * 55);
                    bool touch = l.S(i, "touch") == "1";
                    if (touch) using (Brush y = new SolidBrush(Color.Gold)) { float cx = ox + l.L(at, "cx") * S, cy = oy + l.L(at, "cz") * S; g.FillEllipse(y, cx - 6, cy - 6, 12, 12); g.DrawEllipse(Pens.Black, cx - 6, cy - 6, 12, 12); }
                    g.ResetClip();
                    T(g, nm[k], v.X + 16, v.Y + 10, 17, Ink, true, 0); T(g, off[k], v.Right - 16, v.Y + 12, 14, Ink, false, 2);
                    float ty = v.Y + 284; T(g, "중심 거리 " + l.L(at, "dist").ToString("0.000", CultureInfo.InvariantCulture) + " m", v.X + 16, ty, 17, Ink, true, 0);
                    T(g, touch ? "접촉 중" : i > first ? "분리됨" : "접근 중", v.Right - 16, ty, 16, touch ? Red : Ink, true, 2);
                    T(g, "사람 " + Speed(l, at, "pvx", "pvz"), v.X + 16, ty + 34, 15, Blue, true, 0); T(g, "좀비 " + Speed(l, at, "zvx", "zvz"), v.Right - 16, ty + 34, 15, Red, true, 2);
                    T(g, "스텝 충격량 " + l.F(i, "impulse").ToString("0.0", CultureInfo.InvariantCulture) + " N·s", v.X + 16, ty + 62, 14, Ink, false, 0);
                }
                T(g, "화살표는 속도, 노란 점은 접촉점입니다. AI와 피해 판정이 없는 시험이며 PIE나 실기기 기록이 아닙니다.", 24, 540, 14, Ink, false, 0);
            }
            w.Add(b, 5); at += slow ? 0.75f : 3f;
        }
        return "contact.gif " + frames + " frames";
    }
    static string Speed(Log l, float at, string x, string z) { float a = l.L(at, x), b = l.L(at, z); return Math.Sqrt(a * a + b * b).ToString("0.00", CultureInfo.InvariantCulture) + " m/s"; }
    static void Arrow(Graphics g, Color c, float x, float y, float dx, float dy)
    {
        if (dx * dx + dy * dy < 9) return;
        using (Pen p = new Pen(c, 3)) { p.CustomEndCap = new AdjustableArrowCap(3.5f, 4); g.DrawLine(p, x, y, x + dx, y + dy); }
    }
}
'@
Add-Type -TypeDefinition $source -ReferencedAssemblies System.Drawing
$names = @('휴대폰 회전', '왼쪽으로 이동', '공격 준비 중 후퇴', '빗나감', '오른쪽으로 이동', '다시 추격', '두 번째 공격 명중')
[Render]::Chase("$evidence\chase.csv", "$evidence\chase.gif", $names)
[Render]::Contact("$evidence\contact.csv", "$evidence\contact.gif")
