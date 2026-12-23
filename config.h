#pragma once
// ============================================================
//  config.h —— 🎛️ 可调旋钮（本项目所有「数字常量」都在这）
// ============================================================
//  拆分后的第 1 个模块。想调游戏平衡（血量条尺寸、回费速度、冷却、
//  动画快慢、弹速…），基本只用改这个文件，不必碰逻辑或美术代码。
//
//  这里全是 constexpr / const —— 命名空间下的 const 是「内部链接」，
//  放在头文件里被多个 .cpp 各自包含也不会重定义，所以【不需要 extern】。
//  （这正是我们按「前端/后端」拆分能躲开 extern 的第一步。）
//
//  现在是纯数字常量、不依赖任何库；坐标类型 Cell 与 cellCenter 已挪到 game.h
//  （那里的「运算符重载」是学生任务）。
// ============================================================

// ---------- 棋盘 / 网格 ----------
constexpr int GRID_W = 11;   // 地图列数（对应关卡图）
constexpr int GRID_H = 5;    // 地图行数

constexpr int   BOARD_W = 800;                     // 棋盘显示尺寸（16:9，配合关卡图）
constexpr int   BOARD_H = 450;
constexpr float CELL_W  = float(BOARD_W) / GRID_W; // ≈ 88.9（非正方格没关系）
constexpr float CELL_H  = float(BOARD_H) / GRID_H; // = 112.5
constexpr int   HUD_W    = 200;   // 右侧信息栏宽度
constexpr int   DEPLOY_H = 96;    // 底部「部署栏」高度
// 注：初始费用/回费速度/生命/最大部署数 = 本文件末尾的 GameConfig（本局关卡参数，Game 构造用它）。

// 背景图里「地板区域」的裁剪框（像素，基于原图）。渲染出来的关卡图四周有机械/护栏/墙，
// 真正的地砖只占中间一块；裁掉四周、把地板那块铺满棋盘，才和逻辑网格对齐。
// 想微调对齐就改这 4 个数（框越小=贴图放得越大；main_01-03.png 原图 512×512）。
constexpr int MAP_CROP_X = 5,   MAP_CROP_Y = 40;    // 裁剪框左上角
constexpr int MAP_CROP_W = 500, MAP_CROP_H = 370;   // 裁剪框宽、高

// ---------- 时间 / 冷却 / 动画（秒或角度）----------
const float DEPLOY_COOLDOWN = 60.f;   // 干员撤退/倒下后，多少秒才能再部署
const float ATK_ANIM_TIME  = 0.18f;   // 攻击动画时长（秒）
const float ATK_WOBBLE_DEG = 12.f;    // 攻击时贴图最大摇摆角度
const float PROJECTILE_SPEED = 1000.f;      // 弹体飞行速度（像素/秒，决定飞行时长）
const float SNIPER_ARROW_BASE_DEG = 45.f;   // 箭矢贴图原生朝向修正（右上≈-45° → +45° 对齐飞行方向）


// ---------- 本局关卡参数（在这里调本关的初始费用/回费/生命/上限）----------
// Game 构造用它开局（main.cpp 里 `Game game;` 即用下面这些默认值）。纯 int/float，无库依赖。
struct GameConfig {
    int   startDp     = 0;      // 初始部署费用（=0 → 开局逼玩家先铺先锋滚经济，突出先锋）
    float dpInterval  = 1.0f;   // 每隔多少秒回 1 点部署费（越小 = 回费/增长越快）
    int   startLife   = 100;    // 初始生命值
    int   maxDeployed = 7;      // 场上最多同时部署几个干员
};
