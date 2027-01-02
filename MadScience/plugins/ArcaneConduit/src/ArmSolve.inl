    using V = RE::NiPoint3;
    using M = RE::NiMatrix3;
    using Obj = RE::NiAVObject;
    struct Bone
    {
        RE::NiPointer<Obj> node;
        M base{}, applied{};
        bool dirty = false;
        void Read()
        {
            if (!node) return;
            if (dirty && node->local.rotate == applied) node->local.rotate = base;
            base = node->local.rotate;
            dirty = false;
        }
        void Write(const M& m)
        {
            if (!node) return;
            applied = m;
            node->local.rotate = m;
            dirty = true;
        }
        void Bind(Obj* root, const std::string& name)
        {
            Read();
            node = RE::NiPointer<Obj>(root ? root->GetObjectByName(RE::BSFixedString{name.c_str()}) : nullptr);
        }
    };
    M Rotation(V axis,float radians)
    {
        RE::NiQuaternion q;
        q.FromAngleAxis(radians,axis);
        M r;
        q.ToMatrix(r);
        return r;
    }
    M Swing(V from,V to)
    {
        (void)from.Unitize();
        (void)to.Unitize();
        V axis = from.Cross(to);
        const float sine = axis.Unitize();
        // This CommonLib build repeats row zero in NiMatrix3::IDENTITY.
        if (!(sine>1e-5f)) return M(1,0,0,0, 0,1,0,0, 0,0,1,0);
        const float angle = std::atan2(sine,from.Dot(to));
        // NiQuaternion::ToMatrix maps a positive angle to the transposed rotation.
        return Rotation(axis,-angle);
    }
    // Project unreachable requests onto the arm's reach sphere. Preserve
    // the animated elbow plane and keep a little bend even at full reach.
    bool Solve(V elbow,V wrist,V goal,V pole,V& bend,V& end)
    {
        const float a=elbow.Length(), b=(wrist-elbow).Length();
        const float distance=goal.Unitize();
        if (!(a>.12f && b>.12f && a<.55f && b<.55f && distance>.04f && distance<1.6f)) return false;
        const float d=std::clamp(distance,std::abs(a-b)+.012f,a+b-.004f);
        V side=elbow-goal*elbow.Dot(goal);
        if (side.Unitize()<.025f) {
            side=pole-goal*pole.Dot(goal);
            if (!(side.Unitize()>.001f)) return false;
        }
        const float along=(a*a-b*b+d*d)/(2.f*d);
        const float across=std::sqrt(std::max(0.f,a*a-along*along));
        bend=goal*along+side*across;
        end=goal*d;
        return true;
    }
