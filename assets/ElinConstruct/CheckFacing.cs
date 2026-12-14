using System;
using System.IO;
using System.Reflection;

public class CheckFacing {
    public static void Main(string[] args) {
        AppDomain.CurrentDomain.AssemblyResolve += delegate(object sender, ResolveEventArgs e) {
            string file = new AssemblyName(e.Name).Name+".dll";
            foreach (var folder in new[]{"Elin_Data/Managed","BepInEx/core","BepInEx/plugins"}) {
                string path = Path.Combine(args[0],folder,file);
                if (File.Exists(path)) return Assembly.LoadFrom(path);
            }
            return null;
        };
        var type=Assembly.LoadFrom(args[1]).GetType("CustomRaceClassCreator.CreaturePaperdolls",true);
        const BindingFlags flags=BindingFlags.Static | BindingFlags.NonPublic;
        var facing=type.GetMethod("Facing",flags);
        var select=type.GetMethod("ArtFor",flags);
        int[] rows={6,2,4,0,5,1,7,3};
        int count=0;
        for(int i=-24;i<24;i++) foreach(float delta in new[]{-22.5f,-.01f,0f,22.49f}) {
            int row=(int)facing.Invoke(null,new object[]{45f*i+delta});
            if(row!=rows[i&7])throw new Exception("Bad row "+i+" "+delta);
            count++;
        }
        Action<int,bool,int,bool,int,string> check=(t,f,s,b,r,name)=>{
            var value=(string)select.Invoke(null,new object[]{t,f,s,b,r});
            if(value!=name)throw new Exception("Unexpected route "+t+" "+r+" "+value);
        };
        check(0,false,0,false,0,null);
        check(0,false,0,true,0,"BloodThrall");
        check(10,false,1,false,0,"ShadowWraith");
        check(13,false,1,false,0,"DreamGuardian");
        check(14,false,0,false,0,"ClayGolem");
        check(14,false,1,false,0,null);
        check(14,true,2,false,0,"StoneWraith");
        check(19,false,1,false,0,"LesserDemon");
        check(22,false,1,false,0,"BloodThrall");
        check(0,false,0,false,6,"BoneGolem");
        check(0,false,0,false,17,"CrystalSkeleton");
        check(0,false,0,false,31,"Ghoul");
        check(21,false,2,false,0,null);
        Console.WriteLine("PASS "+count+" angle checks and 13 art routes");
    }
}
