using System;
using System.Drawing;
using System.Reflection;
using System.Windows.Forms;

[assembly: AssemblyTitle("罪城暖暖工作台")]
[assembly: AssemblyProduct("罪城暖暖工作台")]
[assembly: AssemblyVersion("1.0.1.0")]
[assembly: AssemblyFileVersion("1.0.1.0")]
[assembly: AssemblyInformationalVersion("1.0.1")]
[assembly: AssemblyDescription("独立版 v1.0.1 · 人物采集、换脸、试妆、防花妆、体型与肤色")]

internal class NuanNuanWindow : Form
{
    internal const string Brand = "罪城暖暖工作台";
    internal const string Title = Brand + " · 独立版 v1.0.1";
    // Keep the complete icon directory available to WinForms for both WM_SETICON sizes.
    internal static readonly Icon Symbol = new Icon(typeof(NuanNuanWindow), "NuanNuan.ico");
    internal NuanNuanWindow() { Icon = Symbol; }
}
