using System;
using System.Drawing;
using System.Reflection;
using System.Windows.Forms;

[assembly: AssemblyTitle("罪城暖暖工作台")]
[assembly: AssemblyProduct("罪城暖暖工作台")]
[assembly: AssemblyDescription("人物采集、换脸、妆容、体型与肤色调整")]

internal class JingHuiWindow : Form
{
    internal const string Brand = "罪城暖暖工作台";
    // Keep the complete icon directory available to WinForms for both WM_SETICON sizes.
    internal static readonly Icon Symbol = new Icon(typeof(JingHuiWindow), "JingHui.ico");
    internal JingHuiWindow() { Icon = Symbol; }
}


