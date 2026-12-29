// Standalone Windows console tool. .NET Framework 4.5+, no PowerShell or installer.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Net;
using System.Net.NetworkInformation;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Threading.Tasks;

static class Q10Ping {
    // IPv4 MIB_IPFORWARDROW. Addresses are in network byte order.
    [StructLayout(LayoutKind.Sequential)]
    struct Route {
        public uint dest, mask, policy, nextHop, index, type, proto, age, asn;
        public uint metric1, metric2, metric3, metric4, metric5;
    }
    [DllImport("iphlpapi.dll", ExactSpelling=true)]
    static extern uint GetBestRoute(uint dest, uint source, out Route route);
    static Route Lookup(IPAddress target) {
        Route r;
        uint error=GetBestRoute(BitConverter.ToUInt32(target.GetAddressBytes(),0),0,out r);
        if(error!=0) throw new IOException("找不到通往 "+target+" 的路由，错误码 "+error);
        return r;
    }
    static NetworkInterface Interface(uint index) {
        foreach(var n in NetworkInterface.GetAllNetworkInterfaces()) {
            if(n.OperationalStatus!=OperationalStatus.Up || !n.Supports(NetworkInterfaceComponent.IPv4)) continue;
            var ip=n.GetIPProperties().GetIPv4Properties();
            if(ip!=null && ip.Index==index) return n;
        }
        throw new IOException("网卡未连接，请检查 Q10 Wi-Fi。");
    }
    static bool SamePath(IPAddress target,IPAddress gateway,uint index) {
        var r=Lookup(target);
        return r.index==index && r.nextHop==BitConverter.ToUInt32(gateway.GetAddressBytes(),0)
            && Lookup(gateway).index==index;
    }
    sealed class Sample {
        public string phase,time;
        public double rx,tx;
        public Task<Result> lan,wan;
    }
    sealed class Result {
        public long? ms;
        public string status;
    }
    static async Task<Result> Measure(IPAddress ip) {
        try {
            using(var ping=new Ping()) {
                var r=await ping.SendPingAsync(ip,3000,new byte[32]);
                return new Result {status=r.Status.ToString(),ms=r.Status==IPStatus.Success?(long?)r.RoundtripTime:null};
            }
        } catch(PingException) {return new Result {status="Error"};}
    }
    static string Summary(IEnumerable<Result> samples) {
        var all=samples.ToList();
        var ok=all.Where(r=>r.ms.HasValue).Select(r=>r.ms.Value).OrderBy(x=>x).ToArray();
        int n=ok.Length;
        if(n==0) return "无成功回复，共 "+all.Count+" 次";
        return String.Format("中位 {0}  P95 {1}  峰值 {2} ms  未成功 {3}/{4}",
            ok[(n-1)/2],ok[(int)Math.Ceiling(n*0.95)-1],ok[n-1],all.Count-n,all.Count);
    }
    static int Run(bool test,bool check) {
        IPAddress target=IPAddress.Parse("211.97.94.136"),gateway;
        uint index;
        if(test) {
            gateway=target=IPAddress.Loopback;
            index=(uint)NetworkInterface.LoopbackInterfaceIndex;
        } else {
            var route=Lookup(target);
            index=route.index;
            var nic=Interface(index);
            gateway=new IPAddress(BitConverter.GetBytes(route.nextHop));
            Console.WriteLine("网卡 {0}    下一跳 {1}    外网 {2}",nic.Name,gateway,target);
            if(nic.NetworkInterfaceType!=NetworkInterfaceType.Wireless80211 || route.nextHop==0 ||
                !SamePath(target,gateway,index)) {
                Console.WriteLine("外网目标没有直接走无线网关。请先连接 Q10 Wi-Fi，检查 VPN、代理和其他默认路由。");
                return 2;
            }
            if(check) return 0;
            Console.WriteLine("请核对网关属于 Q10，准备好测速页面。按回车开始，看到绿色提示再手动启动测速。");
            if(Console.ReadLine()==null) return 1;
            if(!SamePath(target,gateway,index)) throw new IOException("网关已改变，请重新打开测试工具。");
        }
        string file=Path.Combine(AppDomain.CurrentDomain.BaseDirectory,
            "Q10-ping-"+DateTime.Now.ToString("yyyyMMdd-HHmmss-fff")+(test?"-loopback":"")+".csv");
        int idle=test?1:12, load=test?2:45, total=idle+load+(test?1:10);
        var rows=new List<Sample>();
        var prev=Interface(index).GetIPv4Statistics();
        var clock=Stopwatch.StartNew();
        double last=0;
        bool changed=false;
        for(int i=0;i<=total;i++) {
            int wait=i*1000-(int)clock.ElapsedMilliseconds;
            if(wait>0) Thread.Sleep(wait);
            var counters=Interface(index).GetIPv4Statistics();
            double now=clock.Elapsed.TotalSeconds;
            if(i>0) {
                rows[i-1].rx=(counters.BytesReceived-prev.BytesReceived)*8e-6/(now-last);
                rows[i-1].tx=(counters.BytesSent-prev.BytesSent)*8e-6/(now-last);
            }
            prev=counters;
            last=now;
            if(!test && !SamePath(target,gateway,index)) { changed=true; break; }
            if(i==total) break;
            if(i==0) Console.WriteLine("空闲采样 {0} 秒，暂不测速。",idle);
            if(i==idle) {
                Console.ForegroundColor=ConsoleColor.Green;
                Console.WriteLine("现在开始测速或下载，负载窗口 {0} 秒。",load);
                Console.ResetColor();
            } else if(i==idle+load) Console.WriteLine("请停止测速，等待恢复采样。");
            else if(i>idle && i<idle+load && (i-idle)%5==0)
                Console.WriteLine("负载窗口还剩 {0} 秒。",idle+load-i);
            rows.Add(new Sample {phase=i<idle?"idle":i<idle+load?"load":"recovery",
                time=DateTime.Now.ToString("HH:mm:ss.fff"),lan=Measure(gateway),wan=Measure(target)});
        }
        if(rows.Count==0) throw new IOException("路由已改变，请重新开始。");
        using(var writer=new StreamWriter(new FileStream(file,FileMode.CreateNew,FileAccess.Write),new UTF8Encoding(true))) {
            writer.WriteLine("phase,second,sent_at,rx_Mbps,tx_Mbps,lan_ms,lan_status,wan_ms,wan_status");
            for(int i=0;i<rows.Count;i++) {
                var s=rows[i]; var l=s.lan.Result; var w=s.wan.Result;
                writer.WriteLine(String.Format(CultureInfo.InvariantCulture,
                    "{0},{1},{2},{3:F2},{4:F2},{5},{6},{7},{8}",s.phase,i,s.time,s.rx,s.tx,l.ms,l.status,w.ms,w.status));
            }
        }
        foreach(var part in rows.GroupBy(r=>r.phase)) {
            var name=part.Key=="idle"?"空闲":part.Key=="load"?"负载":"恢复";
            Console.WriteLine("{0}  网关  {1}",name,Summary(part.Select(s=>s.lan.Result)));
            Console.WriteLine("{0}  外网  {1}",name,Summary(part.Select(s=>s.wan.Result)));
        }
        Console.WriteLine("明细已保存到 "+file);
        if(changed) {Console.WriteLine("路由在测试中改变，本轮提前结束，结果仅供参考。");return 2;}
        if(test && rows.Any(s=>!s.lan.Result.ms.HasValue || !s.wan.Result.ms.HasValue)) return 1;
        return 0;
    }
    static int Main(string[] args) {
        bool test=args.Contains("--self-test"),check=args.Contains("--check");
        try { return Run(test,check); }
        catch(Exception ex) { Console.WriteLine("测试未完成，"+ex.GetBaseException().Message); return 1; }
        finally {
            if(!test && !check && !Console.IsInputRedirected) {
                Console.WriteLine("按回车退出。"); Console.ReadLine();
            }
        }
    }
}
