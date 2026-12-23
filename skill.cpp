// ============================================================
//  skill.cpp —— 🎯 技能(Skill) + 增益(Buff) 的各「子类」实现 + skillFor
// ============================================================
//  基类声明在 skill.h；这里写各子类——它们的 activate/apply 函数体要用到【完整的】
//  Operator/Game/Enemy/OP_DEF，所以本文件 include game.h（拿到全部定义）。
//  最后一段 skillFor 决定「每个干员部署时挂哪个技能」。
//
//  【本文件是 M5 作业的主战场】。现在只剩 3 个「空壳」子类——DpSkill / AtkBuff /
//  AtkBuffSkill：它们的 class 定义、构造函数、skillFor 绑定都写好了，只有 activate /
//  apply 的【函数体】是空的（标 ★ 的地方）。所以技能能充能、能触发，但暂时不产生效果。
//  你要做的，就是照 INSTRUCTIONS.md 把这些空体补全，再照它们的样子写出更多技能 / 增益
//  子类（回血 / 防御 / 攻速 / 直接伤害 / 光环…）。基类 Skill / Buff 在 skill.h，不用改。
// ============================================================

#include "game.h"      // 带出 skill.h + 完整 Operator/Game/Enemy/OP_DEF/OP_* 等
#include <algorithm>   // std::min / std::max
#include <memory>      // std::make_unique


// ---------- 技能（Skill：多态）----------

// 回费：放技能时给玩家增加部署费用（DP）。
class DpSkill : public Skill {
public:
    int dpAmount;   // 回费数值
    DpSkill(const char* name_, float initialSP_, float totalSP_, bool autoTrigger_, const char* fxText_, int dpAmount_) : Skill(name_, initialSP_, totalSP_, autoTrigger_, fxText_), dpAmount(dpAmount_) {}   // 回费技能的固定属性传给基类构造（名 / 初始·满技力 / 自动 / 特效文字）
    void activate(Operator& op, Game& game) const override {
        /* ★任务1：把「回费」做出来——给玩家的部署费用 game.dp 加上 dpAmount。（一行即可。） */
    }
};


// ---------- 增益（Buff：第二个多态层次）----------

// 乘法型攻击力增益：把有效攻击力「先乘 mult 再加 add」（每帧从 base_cs 重算时叠加，见 Game::update）。
class AtkBuff : public Buff {
public:
    float mult = 1.5;   // 攻击力倍率（1.5 = ×1.5）
    float add  = 0.f;   // 攻击力加成（再加多少点）

    AtkBuff(float duration_, float mult_ = 1.0f, float add_ = 0.f) : Buff(duration_, "+A"), mult(mult_), add(add_) {}   // 增益的固定属性传给基类构造（持续时间 / 脚下显示标签）
    void apply(CombatStats& cs) const override {
        /* ★任务3：把「攻击力增益」做出来——把 cs.atk 「先乘 mult 再加 add」（结果转回 int）。 */
    }
};

// 施加「攻击强化」的技能：activate 时给自己挂一个 AtkBuff（一个多态对象 Skill 造出另一个多态对象 Buff）。
class AtkBuffSkill : public Skill {
public:
    float mult, add, duration;   // 给出去的 buff 的倍率 / 加成 / 持续时间
    AtkBuffSkill(const char* name_, float initialSP_, float totalSP_, bool autoTrigger_, const char* fxText_, float mult_, float add_, float duration_)
        : Skill(name_, initialSP_, totalSP_, autoTrigger_, fxText_), mult(mult_), add(add_), duration(duration_) {}
    void activate(Operator& self, Game& game) const override {
        /* ★任务3：给「自己(self)」挂一个持续 duration 秒的 AtkBuff（倍率 mult、加成 add）：
                    self.buffs.push_back(std::make_unique<AtkBuff>(duration, mult, add)); */
    }
};


// ============================================================
//  ↓↓↓ 下面就是你要「照上面的样子」补充的地方（按 INSTRUCTIONS.md 的任务顺序）↓↓↓
//    · 任务2：回血技能类 HpSkill（照 DpSkill 写）
//    · 任务4：DefBuff/DefBuffSkill、IntervalBuff/IntervalBuffSkill、RngBuff/AtkRngBuffSkill
//    · 任务5：直接伤害技能类 DmgSkill（作用于敌人，不是给自己挂 buff）
//    · 任务6：光环技能类 SilverashSkill（给 5×5 友军按职业挂 buff）
//  写好一个子类后，别忘了到下面 skillFor 里给对应干员加一个 case。
// ============================================================


// 为干员「创建」它的技能对象：每个干员部署时造一个属于自己的（不共享，各攒各的技力）。
// 返回 unique_ptr，所有权直接交给干员，干员析构时自动销毁。以后加技能就加一个 case。
std::unique_ptr<Skill> skillFor(int op_id)
{
    switch (op_id)
    {
        case OP_SAILEACH:   return std::make_unique<DpSkill>("费用回复", 20.f, 30.f, false, "+Cost", 15);        // 琴柳（先锋）= 回费（手动，触发冒 +Cost）
        case OP_EYJAFJALLA: return std::make_unique<AtkBuffSkill>("攻击强化", 0.f, 10.f, true, "+Attack", 2.5f, 0.f, 2.1f);   // 艾雅法拉（术师）= 攻击强化（自动，触发冒 +Attack）
        // ★ 任务2/4/5/6：写好新技能子类后，在这里给对应干员加 case
        //    （OP_SHU / OP_YU / OP_EXUSIAI / OP_LOGOS / OP_LEMUEN / OP_SILVERASH）。
        default:            return nullptr;                       // 其余干员暂无技能
    }
}
