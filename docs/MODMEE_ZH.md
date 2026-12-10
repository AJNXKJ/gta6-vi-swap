# Modmee 简体中文补丁（简易汉化 v0.1）

我们给 [Modmee Character Editor](https://github.com/Modmee/modmee-character-editor) 做的简体中文界面补丁，不改任何功能，只翻译界面文字。

## 版本

- v0.1.0：界面汉化（标题/页面名/身体滑条/衣柜分类/部分提示）
- v0.1.1：新增物品名汉化 2929 / 4112 条（保留品牌英文，翻译颜色/款式词，例：247 Big Chug T-Shirt -> 247 Big Chug T恤）

## 为什么做这个

Modmee 是目前唯一能做到「露西亚保持自己的身份（手机/剧情/衣柜），只换头/皮肤/身体」的 mod。它本身是英文界面，社区里还没有中文化（issue #4 是我们发起的多语言询问）。

## 安装

1. 先按 Modmee 官方说明装好 VISE + Modmee（英文版能正常打开）
2. 关闭游戏
3. 备份 VISE 目录/plugins/modmee_core/modmee_core.dll
4. 用补丁包里的 modmee_core.dll 覆盖它
5. 启动游戏 -> 读档 -> 按 F5 打开编辑器，界面即为中文

## 汉化范围（简易版 v0.1）

- 标题：Modmee 角色创建器、露西亚 / 杰森
- 页面名：某人的外观 / 面部 / 发型与胡须 / 妆容与指甲 / 纹身 / 衣服 / 首饰与配饰 / 身体
- 身体分组：胸部 / 腹部与腰部 / 髋部与臀部 / 手臂与肩部 / 颈部与头部 / 腿部
- 身体控制：体脂、肌肉、各部位滑条名、更多/更少
- 衣柜分类名（发型/发色/胡须/妆容/指甲/纹身/穿孔/牙饰/胸毛等）
- 部分提示语、菜单项

## 已知限制

- 物品品牌名（如 247 Big Chug T-Shirt）保留英文：游戏内品牌/款式名，不做生硬翻译
- 部分日志和边缘提示仍为英文
- 简易汉化第一版，后续可继续扩充词表

## 下载 / 校验

见本仓库 Release：modmee-zh-v0.1.1

- 文件: modmee-zh-v0.1.0.zip
- sha256: 9465135cdb6e6fc5fec95e05bde97b4eb01b783502565b0960318e5d63a9a0d9

## 构建（从源码）

1. 下载 Modmee 源码（GPL-3.0）
2. 运行包里的 zh_patch.py（改 SRC/BASE 两个路径）生成中文源码
3. 用作者同款 MSVC 编译：

cl /LD /std:c++20 /EHa /utf-8 /bigobj /MT /O2 /DLOOK_ONLY /D_CRT_SECURE_NO_WARNINGS /I "<VISE SDK include>" plugin.cpp /link /DLL user32.lib gdi32.lib psapi.lib ole32.lib shell32.lib advapi32.lib

补丁包附带 source/ 即补丁后的完整源码（GPL-3.0 要求）。

## 署名 / 许可

- Modmee Character Editor: Modmee，GPL-3.0
- Z-ROX 数据: KLVS 与 Z-ROX 贡献者，GPL-3.0
- VISE: letilav0，MIT
- Kerosene 衣柜目录: ACDevkit 与贡献者，MIT
- 本汉化补丁: AJNXKJ（AI 辅助制作，仅翻译文本），GPL-3.0

AI 辅助说明：本补丁的翻译词表和补丁脚本由 AI 编码代理协助完成；未修改 Modmee 的功能逻辑。

## 风险说明

汉化补丁只是界面文字替换，不改变 Modmee 的任何功能；出问题时用备份的原版 DLL 换回即可。
