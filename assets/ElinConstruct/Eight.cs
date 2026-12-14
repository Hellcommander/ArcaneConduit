using System;
using System.IO;
using UnityEngine;
using HarmonyLib;
namespace CustomRaceClassCreator
{
    public static partial class CreaturePaperdolls
    {
        // Map ground-plane angles to projected rows. Do not change the provider's four equipment slots.
        private static readonly int[] Rows = {6,2,4,0,5,1,7,3};
        internal static int Facing(float angle) => Rows[Mathf.FloorToInt(Mathf.Repeat(angle + 22.5f, 360f) / 45f) & 7];

        // The same tile can be a wild monster, a transformation or several kinds of summon.
        // Keep shared PCCData untouched and select art when the actual owner is known.
        internal static string? ArtFor(int template, bool fused, int stage, bool servant, int role)
        {
            if (servant) return "BloodThrall";
            switch (template)
            {
                case 10: return "ShadowWraith";
                case 13: return "DreamGuardian";
                case 14: return fused ? "StoneWraith" : stage==0 ? "ClayGolem" : null;
                case 19: return "LesserDemon";
                case 22: return "BloodThrall";
            }
            if (template!=0) return null;
            switch (role)
            {
                case 6: return "BoneGolem";
                case 17: return "CrystalSkeleton";
                case 31: return "Ghoul";
                default: return null;
            }
        }

        private static ClipSet? ActorClips(Card owner, string key)
        {
            if (!(owner is Chara c)) return Clips(key);
            int template = MagicPlus.Schools.SummoningSchool.IsSummon(c) ? c.GetInt(772330) : 0;
            string? art = ArtFor(template, template==14 && MagicPlus.Schools.SummoningSchool.IsFused(c),
                template==14 ? c.GetInt(772339) : 0, c.GetInt(772441)>0, c.GetInt(772230));
            if (art==null || !key.StartsWith(Safe(c.id)+"-",StringComparison.Ordinal)) return Clips(key);
            if (art=="ShadowWraith") return Clips("stalker-shadow-objs-C-0-768") ?? Clips(key);
            if (art=="BoneGolem") return Clips("ancient-golem-objs-CLL-512-1792") ?? Clips(key);
            string id="summon-"+art;
            if (!_clips.TryGetValue(id,out var variant))
                _clips[id]=variant=Eight(id,128,art=="StoneWraith" || art=="ClayGolem" ? 256 : 128);
            return variant ?? Clips(key);
        }

        private static ClipSet? Eight(string key, int width, int height)
        {
            string path = Path.Combine(AnimDir, "..", "Eight", key + ".png");
            if (!File.Exists(path)) return null;
            var tex = new Texture2D(2, 2, TextureFormat.RGBA32, false);
            try
            {
                if (!tex.LoadImage(File.ReadAllBytes(path), true) || tex.width % 15 != 0 || tex.height % 8 != 0 ||
                    tex.width / 15 < 8 || tex.height / 8 < 8 || tex.width / 15 > 256 || tex.height / 8 > 256) throw new InvalidDataException(key);
                tex.filterMode = FilterMode.Point;
                tex.wrapMode = TextureWrapMode.Clamp;
                int w = tex.width / 15, h = tex.height / 8;
                float ppu=100f;
                string calibration=Path.ChangeExtension(path,".ppu");
                if (File.Exists(calibration) && float.TryParse(File.ReadAllText(calibration),
                    System.Globalization.NumberStyles.Float,System.Globalization.CultureInfo.InvariantCulture,
                    out var measured) && measured>=50f && measured<=150f) ppu=measured;
                var result = new ClipSet { Texture = tex };
                void Add(string clip, int start, int n, float fps)
                {
                    var frames = new Sprite[8,n];
                    for (int r=0;r<8;r++)
                        for (int i=0;i<n;i++)
                            frames[r,i] = Sprite.Create(tex, new Rect((start+i)*w,(7-r)*h,w,h),
                                new Vector2(.5f,0f),ppu,0,SpriteMeshType.FullRect);
                    result.Frames[clip]=frames;
                    result.Fps[clip]=fps;
                }
                Add("walk",0,4,10);
                Add("attack",4,4,14);
                Add("cast",8,4,10);
                Add("hit",12,2,12);
                Add("rest",14,1,1);
                return result;
            }
            catch (Exception e)
            {
                UnityEngine.Object.Destroy(tex);
                LastError = "eight " + e.Message;
                return null;
            }
        }
        [HarmonyPatch(typeof(CharaActorPCC),nameof(CharaActorPCC.NextDir))]
        private static class TurnPatch
        {
            static bool Prefix(CharaActorPCC __instance)
            {
                var a=__instance;
                if (!Enabled || a.owner==null || !(a.owner.renderer is CharaRenderer cr) ||
                    cr.pccData==null || !_keys.TryGetValue(cr.pccData,out var key) ||
                    ActorClips(a.owner,key)?.Frames.ContainsKey("walk")!=true) return true;
                a.owner.angle=Mathf.Repeat(45f*(Mathf.FloorToInt((a.owner.angle+22.5f)/45f)+1),360f);
                a.RefreshSprite();
                return false;
            }
        }
        private sealed class Stance { public bool Moving; }
        private static readonly System.Runtime.CompilerServices.ConditionalWeakTable<CharaActorPCC,Stance> Stances =
            new System.Runtime.CompilerServices.ConditionalWeakTable<CharaActorPCC,Stance>();
        private static void WalkEight(CharaActorPCC a, bool? idle)
        {
            if (!Enabled || a == null || a.sr == null || a.owner == null ||
                !(a.owner.renderer is CharaRenderer cr) || cr.pccData == null ||
                !_keys.TryGetValue(cr.pccData,out var key)) return;
            var set = ActorClips(a.owner,key);
            if (set == null || !set.Frames.TryGetValue("walk",out var frames)) return;
            var state=Stances.GetValue(a,_=>new Stance());
            if (idle.HasValue) state.Moving=!idle.Value;
            int i=state.Moving ? a.provider.currentFrame & 3 : 0;
            if (!state.Moving) frames=set.Frames["rest"];
            PaperdollClipRunner.CurrentPose(a,ref frames,ref i);
            var sprite=frames[Facing(a.owner.angle),i];
            var t=sprite.texture;
            var r=sprite.textureRect;
            a.sr.sprite=sprite;
            a.mpb.SetTexture("_MainTex",t);
            a.mpb.SetVector("_Rect",new Vector4(r.xMin/t.width,r.yMin/t.height,r.xMax/t.width,r.yMax/t.height));
            a.mpb.SetFloat("_PixelHeight",sprite.rect.height);
            a.sr.SetPropertyBlock(a.mpb);
        }
        [HarmonyPatch(typeof(CharaActorPCC),nameof(CharaActorPCC.RefreshSprite))]
        private static class FacingPatch { static void Postfix(CharaActorPCC __instance) => WalkEight(__instance,null); }
        [HarmonyPatch(typeof(CharaActorPCC),nameof(CharaActorPCC.NextFrame))]
        private static class StepPatch { static void Postfix(CharaActorPCC __instance) => WalkEight(__instance,false); }
        [HarmonyPatch(typeof(CharaActorPCC),nameof(CharaActorPCC.IdleFrame))]
        private static class StandPatch { static void Postfix(CharaActorPCC __instance) => WalkEight(__instance,true); }
        [HarmonyPatch(typeof(Card),nameof(Card.DamageHP),new[]{typeof(long),typeof(int),typeof(int),typeof(AttackSource),
            typeof(Card),typeof(bool),typeof(Thing),typeof(Chara),typeof(int)})]
        private static class FlinchPatch
        {
            static void Prefix(Card __instance,out int __state) => __state=__instance.hp;
            static void Postfix(Card __instance,int __state)
            {
                if (__instance is Chara c && c.hp>0 && c.hp<__state && c.ExistsOnMap) Play(c,"hit");
            }
        }
    }
}
