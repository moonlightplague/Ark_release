// ============================================================
//  game.cpp —— ⚙️ 后端·规则的「实现」
// ============================================================
//  game.h 里各方法只写了声明（一行），真正的函数体在这。
//  这就是「分离编译」：接口(.h) 与 实现(.cpp) 分家。
//  这里只有游戏逻辑，没有一句 window.draw / 没有一张贴图。
// ============================================================

#include "game.h"
#include <cmath>
#include <algorithm>


// 伤害公式（工具，声明在 game.h）：物理 = 攻击力 - 目标防御；法术 = 攻击力 ×(1 - 目标法抗)；都不低于攻击力的 5%。
int computeDamage(const CombatStats& a, const CombatStats& d)
{
    int base   = a.magic ? int(std::lround(a.atk * (1.0 - d.resist))) : (a.atk - d.def);
    int minDmg = int(std::ceil(0.05 * a.atk));
    return std::max(base, minDmg);
}


// ---------- Enemy ----------

// 构造：从 ENEMY_DEF[t] 取该种敌人的血量/移速/能否被阻挡/战斗属性来初始化（成员初始化列表）。
Enemy::Enemy(Cell start, int rid, int t, int id_, float startDelay)
    : cell(start), prev(start), routeId(rid), type(t), id(id_),
      hp(ENEMY_DEF[t].maxHp), maxHp(ENEMY_DEF[t].maxHp), blockable(ENEMY_DEF[t].blockable),
      cs(ENEMY_DEF[t].cs), atkTimer(cs.interval), atkAnim(0.f), alive(true), blocked(false),
      stepTime(ENEMY_DEF[t].stepTime), step(startDelay) {}

// 每格用时：spawnWaves 排错峰出场时按 type 查表（实例还没造出来）。
float Enemy::stepTimeOf(int t) { return ENEMY_DEF[t].stepTime; }

// 是否已进场（step<0 = 还在场外排队错峰出场）。
bool Enemy::onField() const { return step >= 0.f; }

// 移动一步。blocked=true（同格有干员挡住）时停在原地专心打、不前进。
// 走到终点 E 返回 true（这只漏进了蓝门）。
bool Enemy::update(float dt, bool blocked)
{
    step += dt;
    if (step >= stepTime)
    {
        if (blocked) { step = stepTime; return false; }   // 被干员挡住：不走（战斗结算里去打它）
        step -= stepTime;
        Cell cameFrom = prev;                          // 真正的来路（到达 cell 之前所在的格）——必须先存下来
        prev = cell;                                   // 这一格才成为「上一格」（渲染插值 + 下次判来路用）
        if (isExit(cell)) { alive = false; return true; }   // 已在终点 E → 漏了

        // 沿自己的路线走：邻格里那个「标了 R/E、且不是来路(cameFrom)」的格子就是下一步。
        // （每条路线是一条单线，除起点/终点外每格恰有两个路线邻格，排除来路即得去路。）
        for (Cell d : { DIR_LEFT, DIR_UP, DIR_DOWN, DIR_RIGHT })
        {
            Cell n = cell + d;
            if (inBounds(n) && n != cameFrom)
            {
                char t = routeChar(routeId, n);
                if (t == 'R' || t == 'E') { cell = n; break; }
            }
        }
    }
    return false;
}

// —— Enemy 的封装成员（把「对象对自己做的事」收进对象）——

// 血条比例 = 当前血量 / 最大血量（画血条用）。
float Enemy::hpRatio() const { return float(hp) / float(maxHp); }

// 推进攻击节奏：先衰减出手动画，再累加攻击计时器；攒够一个攻击间隔就返回 true（该出手了）。
bool Enemy::attackReady(float dt)
{
    if (atkAnim > 0.f) { atkAnim -= dt; if (atkAnim < 0.f) atkAnim = 0.f; }
    atkTimer += dt;
    return atkTimer >= cs.interval;
}

void Enemy::onAttack()   { atkTimer = 0.f; atkAnim = ATK_ANIM_TIME; }   // 出手了：计时器归零 + 触发贴图摇一下
void Enemy::holdAttack() { atkTimer = cs.interval; }                    // 没目标：保持就绪，一有目标立刻打

// 挨一下打：按自身防御/法抗把攻击换算成实际伤害扣血；血空了就下场。
void Enemy::takeDamage(const CombatStats& atk)
{
    hp -= computeDamage(atk, cs);
    if (hp <= 0) alive = false;
}


// ---------- Operator ----------

// 构造：从 OP_DEF[op_id] 取该干员的血量/费用/名字/战斗属性/阻挡数/索敌模式来初始化
// （成员初始化列表；可对照上面 Enemy 的构造函数）。
Operator::Operator(Cell c, int op_id)
    : cell(c), id(op_id),
      hp(OP_DEF[op_id].maxHp), maxHp(OP_DEF[op_id].maxHp), cost(OP_DEF[op_id].cost), name(OP_DEF[op_id].name),
      cs(OP_DEF[op_id].cs), blockCount(OP_DEF[op_id].block), target(OP_DEF[op_id].target),
      atkTimer(cs.interval), atkAnim(0.f) {}

// 按干员编号 op_id 查数据（部署前还没有实例时用；都从 OP_DEF 取，不是按职业写死）。
int         Operator::costOf(int op_id) { return OP_DEF[op_id].cost; }   // 部署费用
const char* Operator::nameOf(int op_id) { return OP_DEF[op_id].name; }   // 干员名
int         Operator::role  (int op_id) { return OP_DEF[op_id].role; }   // 职业（OP_SNIPER/DEFENDER/CASTER）

// c 格是否落在本干员攻击范围内（方形：行差、列差都 ≤ 射程半径）。
bool Operator::covers(Cell c) const
{
    return std::abs(c.row - cell.row) <= cs.rangeRadius &&
           std::abs(c.col - cell.col) <= cs.rangeRadius;
}

// 血条比例 = 当前血量 / 最大血量（画血条用）。
float Operator::hpRatio() const { return float(hp) / float(maxHp); }

// 推进攻击节奏：先衰减出手动画，再累加攻击计时器；攒够一个攻击间隔就返回 true。
bool Operator::attackReady(float dt)
{
    if (atkAnim > 0.f) { atkAnim -= dt; if (atkAnim < 0.f) atkAnim = 0.f; }
    atkTimer += dt;
    return atkTimer >= cs.interval;
}

void Operator::onAttack()   { atkTimer = 0.f; atkAnim = ATK_ANIM_TIME; }   // 出手了：计时器归零 + 触发立绘摇一下
void Operator::holdAttack() { atkTimer = cs.interval; }                    // 没目标：保持就绪，一有目标立刻打

// 干员挨打：按自身防御/法抗算实伤扣血（干员没有 alive 字段，倒下由 cullDead 按 hp<=0 处理）。
void Operator::takeDamage(const CombatStats& atk)
{
    hp -= computeDamage(atk, cs);
}


// ---------- Game：编排 ----------

// 按 SCHEDULE 波次表放兵。复用「step<0 = 还没进场」机制：敌人初始 step = -出场时间，
// 到 0 才进场。同组内每只再错开「前一只的每格用时」（前一只走出出怪口，下一只才进，不堆叠）。
void Game::spawnWaves()
{
    enemies.clear();
    int id = 0;
    for (const SpawnGroup& g : SCHEDULE)                       // 逐组
    {
        float t = g.startTime;
        for (int k : g.types)                                 // 组内逐只，按各自移速错峰
        {
            enemies.push_back(Enemy(routeSpawn(g.route), g.route, k, id++, -t));
            t += Enemy::stepTimeOf(k);
        }
    }
    remainingEnemies = int(enemies.size());
    enemiesTotal     = int(enemies.size());                    // 记住本关敌人总数
}

void Game::update(float dt)
{
    if (gameOver) return;

    dpTimer += dt;                                     // DP 每秒回复
    if (dpTimer >= dpInterval) { dpTimer -= dpInterval; ++dp; }

    for (int op_id = 0; op_id < OP_COUNTS; op_id++)     // 干员再部署冷却倒计时
        if (opCooldown[op_id] > 0.f) { opCooldown[op_id] -= dt; if (opCooldown[op_id] < 0.f) opCooldown[op_id] = 0.f; }

    // 1) 移动：同格有干员就可能被挡，但每个干员最多挡「阻挡数(blockCount)」个敌人，多出来的放行
    for (Operator& op : operators) op.blockUsed = 0;   // 每帧先把各干员的「已挡数」清零
    for (Enemy& e : enemies)
        if (e.alive)
        {
            bool blocked = false;
            if (e.onField() && e.blockable)                // 幽灵(blockable=false)无视阻挡：不停步、不占阻挡位
            {
                Operator* op = operatorAt(e.cell);
                if (op && op->blockUsed < op->blockCount) { blocked = true; ++op->blockUsed; }   // 还有空位才挡
            }
            e.blocked = blocked;                       // 存回：供绘制错开 + 战斗结算判定
            if (e.update(dt, blocked)) --life;         // 漏进蓝门 → 扣血
        }

    resolveCombat(dt);                                 // 2) 战斗结算
    cullDead();                                        // 3) 清理阵亡/漏掉的单位

    for (Projectile& p : projectiles) p.t += dt;       // 推进弹体，飞完就回收
    projectiles.erase(std::remove_if(projectiles.begin(), projectiles.end(),
                      [](const Projectile& p){ return p.t >= p.dur; }), projectiles.end());

    // 4) 剩余敌人 = 队列里还剩几个（含未进场的）；再判胜负
    remainingEnemies = int(enemies.size());
    if (life <= 0)                  { gameOver = true; victory = false; }
    else if (remainingEnemies <= 0) { gameOver = true; victory = true;  }
}

// 每帧战斗结算：干员打射程内第一个敌人；敌人打同格挡住自己的干员。
void Game::resolveCombat(float dt)
{
    for (Operator& op : operators)                     // —— 干员攻击 ——
    {
        if (!op.attackReady(dt)) continue;             // 推进冷却；没到攻击间隔就跳过
        Enemy* target = findEnemyInRange(op);
        if (target)
        {
            target->takeDamage(op.cs);                 // 敌人自己按防御/法抗算实伤、血空则下场
            op.onAttack();                             // 计时器归零 + 触发出手动画

            // 远程干员(rangeRadius>0)开火 → 弹体只记「谁发的」(op.id)，前端据此按 <asset>_hit 取贴图/色/旋转
            if (op.cs.rangeRadius > 0)
            {
                sf::Vector2f a = cellCenter(op.cell);  a.y -= CELL_H * 0.2f;
                sf::Vector2f b = cellCenter(target->cell);
                float dur = std::max(0.06f, std::hypot(b.x - a.x, b.y - a.y) / PROJECTILE_SPEED);
                projectiles.push_back(Projectile{ a, b, 0.f, dur, op.id });
            }
        }
        else op.holdAttack();                          // 没目标：保持就绪，一有目标立刻打
    }

    for (Enemy& e : enemies)                           // —— 敌人攻击（只打「挡住自己」的那个干员）——
    {
        if (!e.alive || !e.onField()) continue;
        if (!e.attackReady(dt)) continue;              // 推进冷却；没到攻击间隔就跳过
        // 只有被挡住(blocked)才和干员交战；路过同格但没被挡的敌人不打（阻挡满了从旁边溜过去）
        Operator* target = e.blocked ? operatorAt(e.cell) : nullptr;
        if (target) { target->takeDamage(e.cs); e.onAttack(); }
        else          e.holdAttack();
    }
}

// 清理：干员阵亡 → 进再部署冷却并移除；敌人漏掉/被击杀 → 移除。
void Game::cullDead()
{
    for (size_t i = 0; i < operators.size(); )
    {
        if (operators[i].hp <= 0)
        {
            opCooldown[operators[i].id] = DEPLOY_COOLDOWN;   // 复用「再部署冷却」
            if (retreat == operators[i].cell)
                retreat = { -1, -1 };                          // 正弹着它的撤退按钮就收起
            operators.erase(operators.begin() + i);
        }
        else i++;
    }
    for (size_t i = 0; i < enemies.size(); )
    {
        if (!enemies[i].alive) enemies.erase(enemies.begin() + i);   // 漏掉(update置false)或被击杀
        else i++;
    }
}

// c 格上的干员指针（没有则 nullptr）。
Operator* Game::operatorAt(Cell c)
{
    for (Operator& o : operators)
        if (o.cell == c) return &o;
    return nullptr;
}

// 干员的攻击目标：射程内的敌人中，按该干员的索敌规则(op.target)挑一个。
// switch 放在循环外——每种索敌规则跑自己的一段查找，各自独立、好读。
Enemy* Game::findEnemyInRange(const Operator& op)
{
    switch (op.target)
    {
        // ★ 任务2：加一个 case 处理巡林者「离出口最近」——仿下面默认 case 的循环，
        //   扫一遍够得着的敌人，留 dist2ToNearestExit(e.cell) 最小的那个，最后 return 它。
        //   （dist2ToNearestExit 里用 norm2 + 你在任务1写的 operator-。）
        // ★ 任务3：加一个 case 处理蕾缪安「防御最高」——同法，留 e.cs.def 最大的那个。
        case TARGET_FIRST:
        default:                    // 默认：射程内「第一个」够得着的敌人
        {
            for (Enemy& e : enemies)
            {
                if (!e.alive || !e.onField() || e.hp <= 0 || !op.covers(e.cell)) continue;
                return &e;
            }
            return nullptr;
        }
    }
}

// 当前被点选（正显示信息卡/撤退按钮）的干员；没有则 nullptr。
const Operator* Game::selectedOperator() const
{
    if (retreat.row < 0) return nullptr;
    for (const Operator& o : operators)
        if (o.cell == retreat) return &o;
    return nullptr;
}

// 鼠标左键（mx,my 已是逻辑坐标）：撤退按钮 / 干员卡 / 棋盘，分情况处理。
void Game::handleClick(float mx, float my)
{
    if (gameOver) return;

    // 1) 撤退按钮正弹着，且点在按钮上 → 确认撤退（移走干员 + 进入再部署冷却）
    if (retreat.row >= 0 &&
        retreatButtonRect(retreat).contains(sf::Vector2f{mx, my}))
    {
        retreatAt(retreat);
        retreat = { -1, -1 };                            // 收起按钮
        return;
    }

    // 2) 点干员卡 → 选中（顺便收起撤退按钮）
    for (int op_id = 0; op_id < OP_COUNTS; op_id++)
        if (deployCardRect(op_id).contains(sf::Vector2f{mx, my}))
        {
            selectedId = op_id;
            retreat = { -1, -1 };
            return;
        }

    // 3) 点棋盘
    if (mx < BOARD_W && my < BOARD_H)
    {
        Cell c{ int(my / CELL_H), int(mx / CELL_W) };    // 像素 → 格子(行,列)

        // 3a) 点到已部署的干员 → 切换它头顶的撤退按钮（再点同一个 = 收起）
        if (isCellOccupied(c))
        {
            if (retreat == c) retreat = { -1, -1 };
            else              retreat = c;
            selectedId = -1;                           // 撤退与部署互斥
            return;
        }

        // 3b) 点空格子：收起撤退按钮；若选了干员卡就尝试部署
        retreat = { -1, -1 };
        if (selectedId >= 0 && tryPlaceOperator(c, selectedId))
            selectedId = -1;                           // 部署成功 → 取消选中
    }
}

// 放置规则：由干员【职业】决定——重装(OP_DEFENDER)近战→地面 '#'；其余(狙击/术师)远程→高台 'P'。
bool Game::canPlaceHere(Cell c, int op_id) const
{
    if (c.row < 0 || c.row >= GRID_H || c.col < 0 || c.col >= GRID_W) return false;
    char t = map[c.row][c.col];
    // 由职业定站位：重装(OP_DEFENDER)近战→地面 '#'；其余(狙击/术师)远程→高台 'P'。
    return OP_DEF[op_id].role == OP_DEFENDER ? (t == '#') : (t == 'P');
}
bool Game::isCellOccupied(Cell c) const
{
    for (const Operator& o : operators)
        if (o.cell == c) return true;
    return false;
}
bool Game::isOpDeployed(int op_id) const                 // 这种干员是不是已经有一个在场上了
{
    for (const Operator& o : operators)
        if (o.id == op_id) return true;
    return false;
}
bool Game::tryPlaceOperator(Cell c, int op_id)
{
    if (!canPlaceHere(c, op_id))       return false;   // 地形不对
    if (isCellOccupied(c))             return false;   // 一格只能一个干员
    if (isOpDeployed(op_id))         return false;   // 同种干员只能有一个在场
    if (opCooldown[op_id] > 0.f)       return false;   // 还在再部署冷却中
    if (int(operators.size()) >= maxDeployed) return false;   // 场上干员已达上限
    if (dp < Operator::costOf(op_id))  return false;   // DP 不够
    operators.push_back(Operator(c, op_id));
    dp -= Operator::costOf(op_id);
    return true;
}
// 手动撤退：格子上有干员就移走，返还部署费的一半，并让该种干员进入再部署冷却。
// （只有主动撤退才返费；阵亡走 cullDead，不返。）
bool Game::retreatAt(Cell c)
{
    for (size_t i = 0; i < operators.size(); i++)
        if (operators[i].cell == c)
        {
            dp += operators[i].cost / 2;                       // 返还部署费一半（向下取整）
            opCooldown[operators[i].id] = DEPLOY_COOLDOWN;
            operators.erase(operators.begin() + i);
            return true;
        }
    return false;
}
