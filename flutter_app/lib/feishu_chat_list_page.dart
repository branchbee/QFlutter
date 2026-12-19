import 'package:flutter/services.dart';
import 'package:material_ui/material_ui.dart';
import 'package:qflutter/qflutter.dart';

/// Palette sampled from the Feishu / Lark desktop light theme.
abstract final class FeishuColors {
  static const Color brand = Color(0xFF3370FF);
  static const Color brandHover = Color(0xFF245BDB);
  static const Color brandBg = Color(0xFFE1EAFF);
  static const Color brandBgStrong = Color(0xFFD6E4FF);
  static const Color navBg = Color(0xFFF2F3F5);
  static const Color railBg = Color(0xFFF5F6F7);
  static const Color chatBg = Color(0xFFF5F6F7);
  static const Color surface = Color(0xFFFFFFFF);
  static const Color hover = Color(0xFFF2F3F5);
  static const Color hoverStrong = Color(0xFFEAEBED);
  static const Color selected = Color(0xFFE1EAFF);
  static const Color textPrimary = Color(0xFF1F2329);
  static const Color textSecondary = Color(0xFF51565D);
  static const Color textTertiary = Color(0xFF8F959E);
  static const Color placeholder = Color(0xFFBBBFC4);
  static const Color border = Color(0xFFE5E6EB);
  static const Color inputBorder = Color(0xFFDEE0E3);
  static const Color danger = Color(0xFFF54A45);
  static const Color presence = Color(0xFF34C724);
  static const Color searchBg = Color(0xFFF2F3F5);
  static const Color outgoingBubble = Color(0xFFD6E4FF);
  static const Color disabledBg = Color(0xFFEBECEF);

  static const Color avatarBlue = Color(0xFF4E83FD);
  static const Color avatarIndigo = Color(0xFF7B67FF);
  static const Color avatarTeal = Color(0xFF12B5A5);
  static const Color avatarOrange = Color(0xFFFF8A3D);
  static const Color avatarPink = Color(0xFFF26D7D);
  static const Color avatarGreen = Color(0xFF2BB673);
  static const Color avatarPurple = Color(0xFF9F6BF5);
  static const Color avatarCyan = Color(0xFF1FB6E8);
  static const Color selfAvatar = Color(0xFF245BDB);
}

/// The message-group rail shown between the app navigation and the chat list.
enum FeishuGroup { all, unread, mention, direct, group, topic, bot, muted }

extension FeishuGroupMeta on FeishuGroup {
  String get label => switch (this) {
    FeishuGroup.all => '消息',
    FeishuGroup.unread => '未读',
    FeishuGroup.mention => '@我',
    FeishuGroup.direct => '单聊',
    FeishuGroup.group => '群聊',
    FeishuGroup.topic => '话题',
    FeishuGroup.bot => '机器人',
    FeishuGroup.muted => '免打扰',
  };

  IconData get icon => switch (this) {
    FeishuGroup.all => Icons.chat_bubble_outline,
    FeishuGroup.unread => Icons.mark_chat_unread_outlined,
    FeishuGroup.mention => Icons.alternate_email,
    FeishuGroup.direct => Icons.person_outline,
    FeishuGroup.group => Icons.group_outlined,
    FeishuGroup.topic => Icons.forum_outlined,
    FeishuGroup.bot => Icons.smart_toy_outlined,
    FeishuGroup.muted => Icons.notifications_off_outlined,
  };

  bool accepts(FeishuChat chat) => switch (this) {
    FeishuGroup.all => true,
    FeishuGroup.unread => chat.unread > 0,
    FeishuGroup.mention => chat.mentioned && chat.unread > 0,
    FeishuGroup.direct => chat.kind == FeishuChatKind.direct,
    FeishuGroup.group => chat.kind == FeishuChatKind.group && !chat.isTopic,
    FeishuGroup.topic => chat.isTopic,
    FeishuGroup.bot =>
      chat.kind == FeishuChatKind.bot || chat.kind == FeishuChatKind.service,
    FeishuGroup.muted => chat.muted,
  };
}

enum FeishuChatKind { direct, group, bot, service }

class FeishuTag {
  const FeishuTag(this.label, this.foreground, this.background);

  final String label;
  final Color foreground;
  final Color background;
}

class FeishuAvatarSpec {
  const FeishuAvatarSpec(this.text, this.color);

  final String text;
  final Color color;
}

/// One row of the conversation list. Preview / time / unread / draft are
/// mutable because selecting a chat clears its unread badge, typing syncs the
/// draft into the preview and sending a message updates the preview.
class FeishuChat {
  FeishuChat({
    required this.id,
    required this.name,
    required this.kind,
    required this.preview,
    required this.time,
    this.avatarColor = FeishuColors.avatarBlue,
    this.avatarText = '',
    this.avatarIcon,
    this.tiles = const <FeishuAvatarSpec>[],
    this.tag,
    this.unread = 0,
    this.mentioned = false,
    this.muted = false,
    this.pinned = false,
    this.isTopic = false,
    this.memberCount,
    this.draftText,
  });

  final String id;
  final String name;
  final FeishuChatKind kind;
  final Color avatarColor;
  final String avatarText;
  final IconData? avatarIcon;
  final List<FeishuAvatarSpec> tiles;
  final FeishuTag? tag;
  final bool mentioned;
  final bool muted;
  final bool pinned;
  final bool isTopic;
  final int? memberCount;

  String preview;
  String time;
  int unread;
  String? draftText;

  bool get isGroupLike =>
      kind == FeishuChatKind.group ||
      kind == FeishuChatKind.bot ||
      kind == FeishuChatKind.service;

  bool get hasDraft => draftText != null && draftText!.trim().isNotEmpty;
}

class FeishuReaction {
  const FeishuReaction(this.icon, this.count);

  final IconData icon;
  final int count;
}

class FeishuMessage {
  const FeishuMessage({
    required this.text,
    this.isMe = false,
    this.senderName = '',
    this.avatarText = '',
    this.avatarColor = FeishuColors.avatarBlue,
    this.timeLabel,
    this.fileName,
    this.fileSize,
    this.reactions = const <FeishuReaction>[],
    this.read = false,
  });

  final String text;
  final bool isMe;
  final String senderName;
  final String avatarText;
  final Color avatarColor;
  final String? timeLabel;
  final String? fileName;
  final String? fileSize;
  final List<FeishuReaction> reactions;
  final bool read;
}

class _NavItem {
  const _NavItem(
    this.label,
    this.icon,
    this.activeIcon, {
    this.redDot = false,
  });

  final String label;
  final IconData icon;
  final IconData activeIcon;
  final bool redDot;
}

const List<_NavItem> _navItems = <_NavItem>[
  _NavItem('消息', Icons.chat_bubble_outline, Icons.chat_bubble),
  _NavItem('视频会议', Icons.videocam_outlined, Icons.videocam),
  _NavItem(
    '日历',
    Icons.calendar_today_outlined,
    Icons.calendar_today,
    redDot: true,
  ),
  _NavItem('云文档', Icons.description_outlined, Icons.description),
  _NavItem('多维表格', Icons.grid_on_outlined, Icons.grid_on),
  _NavItem('工作台', Icons.grid_view_outlined, Icons.grid_view_rounded),
  _NavItem('通讯录', Icons.people_outline, Icons.people),
  _NavItem('更多', Icons.more_horiz, Icons.more_horiz),
];

const FeishuTag _botTag = FeishuTag(
  '机器人',
  FeishuColors.brand,
  Color(0xFFEBF1FF),
);
const FeishuTag _serviceTag = FeishuTag(
  '服务台',
  Color(0xFF0FA88F),
  Color(0xFFE6F8F5),
);
const FeishuTag _externalTag = FeishuTag(
  '外部',
  Color(0xFFE07B18),
  Color(0xFFFFF3E6),
);

List<FeishuChat> _createChats() {
  return <FeishuChat>[
    FeishuChat(
      id: 'linxiaowen',
      name: '林晓雯',
      kind: FeishuChatKind.direct,
      preview: '好的，我下午把方案发你',
      time: '10:24',
      pinned: true,
      avatarText: '林',
      avatarColor: FeishuColors.avatarBlue,
    ),
    FeishuChat(
      id: 'product-rd',
      name: '产品研发部',
      kind: FeishuChatKind.group,
      preview: '张伟: 新的组件库文档已更新，大家记得看一下',
      time: '09:48',
      pinned: true,
      unread: 12,
      mentioned: true,
      memberCount: 28,
      tiles: const <FeishuAvatarSpec>[
        FeishuAvatarSpec('张', FeishuColors.avatarBlue),
        FeishuAvatarSpec('赵', FeishuColors.avatarOrange),
        FeishuAvatarSpec('李', FeishuColors.avatarGreen),
        FeishuAvatarSpec('王', FeishuColors.avatarIndigo),
      ],
    ),
    FeishuChat(
      id: 'design-review',
      name: '设计评审群',
      kind: FeishuChatKind.group,
      preview: '我觉得这个方案可以再简化一下交互流程',
      time: '09:12',
      pinned: true,
      unread: 3,
      memberCount: 9,
      draftText: '我觉得这个方案可以再简化一下交互流程',
      tiles: const <FeishuAvatarSpec>[
        FeishuAvatarSpec('苏', FeishuColors.avatarPink),
        FeishuAvatarSpec('陈', FeishuColors.avatarTeal),
        FeishuAvatarSpec('周', FeishuColors.avatarPurple),
        FeishuAvatarSpec('何', FeishuColors.avatarCyan),
      ],
    ),
    FeishuChat(
      id: 'feishu-assistant',
      name: '飞书助手',
      kind: FeishuChatKind.bot,
      preview: '欢迎使用飞书，点击查看新功能介绍',
      time: '昨天',
      avatarIcon: Icons.auto_awesome,
      avatarColor: FeishuColors.avatarBlue,
      tag: _botTag,
    ),
    FeishuChat(
      id: 'frontend',
      name: '前端技术交流群',
      kind: FeishuChatKind.group,
      preview: '李沐阳: 新版 Flutter 引擎的渲染性能提升很明显',
      time: '昨天',
      unread: 99,
      muted: true,
      memberCount: 132,
      tiles: const <FeishuAvatarSpec>[
        FeishuAvatarSpec('李', FeishuColors.avatarCyan),
        FeishuAvatarSpec('张', FeishuColors.avatarIndigo),
        FeishuAvatarSpec('王', FeishuColors.avatarTeal),
        FeishuAvatarSpec('孙', FeishuColors.avatarOrange),
      ],
    ),
    FeishuChat(
      id: 'zhouzihao',
      name: '周子豪',
      kind: FeishuChatKind.direct,
      preview: '[文件] Q3 产品规划.pdf',
      time: '昨天',
      avatarText: '周',
      avatarColor: FeishuColors.avatarOrange,
    ),
    FeishuChat(
      id: 'wangzihan',
      name: '王梓涵',
      kind: FeishuChatKind.direct,
      preview: '收到，辛苦啦',
      time: '昨天',
      avatarText: '王',
      avatarColor: FeishuColors.avatarPink,
    ),
    FeishuChat(
      id: 'market',
      name: '市场部通知',
      kind: FeishuChatKind.group,
      preview: '下周一上午 10 点全员例会，请准时参加',
      time: '周三',
      unread: 2,
      muted: true,
      memberCount: 46,
      tiles: const <FeishuAvatarSpec>[
        FeishuAvatarSpec('市', FeishuColors.avatarPurple),
        FeishuAvatarSpec('场', FeishuColors.avatarBlue),
        FeishuAvatarSpec('通', FeishuColors.avatarGreen),
        FeishuAvatarSpec('知', FeishuColors.avatarOrange),
      ],
    ),
    FeishuChat(
      id: 'chensiyuan',
      name: '陈思远',
      kind: FeishuChatKind.direct,
      preview: '评论了你的文档「消息模块改版方案」：这里的数据需要再确认一下',
      time: '周三',
      unread: 1,
      avatarText: '陈',
      avatarColor: FeishuColors.avatarTeal,
    ),
    FeishuChat(
      id: 'hr',
      name: 'HR 服务台',
      kind: FeishuChatKind.service,
      preview: '你的年假申请已通过审批',
      time: '周二',
      avatarIcon: Icons.support_agent,
      avatarColor: FeishuColors.avatarGreen,
      tag: _serviceTag,
    ),
    FeishuChat(
      id: 'zhangruoxi',
      name: '张若曦',
      kind: FeishuChatKind.direct,
      preview: '好的，那我们周四下午三点同步一下',
      time: '周二',
      avatarText: '张',
      avatarColor: FeishuColors.avatarPurple,
    ),
    FeishuChat(
      id: 'customer',
      name: '客户成功团队',
      kind: FeishuChatKind.group,
      preview: '赵敏: 客户反馈已经整理到共享文档里了',
      time: '周一',
      memberCount: 16,
      tiles: const <FeishuAvatarSpec>[
        FeishuAvatarSpec('赵', FeishuColors.avatarOrange),
        FeishuAvatarSpec('钱', FeishuColors.avatarBlue),
        FeishuAvatarSpec('孙', FeishuColors.avatarPink),
        FeishuAvatarSpec('李', FeishuColors.avatarGreen),
      ],
    ),
    FeishuChat(
      id: 'topic-launch',
      name: 'V7.2 版本上线',
      kind: FeishuChatKind.group,
      preview: '孙悦: 回归测试已全部通过，可以按计划发布',
      time: '周一',
      unread: 5,
      isTopic: true,
      memberCount: 12,
      tiles: const <FeishuAvatarSpec>[
        FeishuAvatarSpec('孙', FeishuColors.avatarPurple),
        FeishuAvatarSpec('赵', FeishuColors.avatarCyan),
        FeishuAvatarSpec('张', FeishuColors.avatarBlue),
        FeishuAvatarSpec('王', FeishuColors.avatarOrange),
      ],
    ),
    FeishuChat(
      id: 'limuyang',
      name: '李沐阳',
      kind: FeishuChatKind.direct,
      preview: '代码已提交，麻烦帮忙 review 一下',
      time: '12/15',
      avatarText: '李',
      avatarColor: FeishuColors.avatarCyan,
    ),
    FeishuChat(
      id: 'arch',
      name: '架构讨论组',
      kind: FeishuChatKind.group,
      preview: '王工: 离线纹理方案已经验证通过，帧率稳定在 60fps',
      time: '12/14',
      memberCount: 8,
      tiles: const <FeishuAvatarSpec>[
        FeishuAvatarSpec('王', FeishuColors.avatarGreen),
        FeishuAvatarSpec('李', FeishuColors.avatarCyan),
        FeishuAvatarSpec('陈', FeishuColors.avatarTeal),
        FeishuAvatarSpec('周', FeishuColors.avatarPurple),
      ],
    ),
    FeishuChat(
      id: 'partner',
      name: '渠道合作对接群',
      kind: FeishuChatKind.group,
      preview: '刘洋: 合同盖章版已经寄出，单号稍后发群里',
      time: '12/13',
      memberCount: 14,
      tag: _externalTag,
      tiles: const <FeishuAvatarSpec>[
        FeishuAvatarSpec('刘', FeishuColors.avatarBlue),
        FeishuAvatarSpec('洋', FeishuColors.avatarOrange),
        FeishuAvatarSpec('合', FeishuColors.avatarPink),
        FeishuAvatarSpec('作', FeishuColors.avatarIndigo),
      ],
    ),
  ];
}

Map<String, List<FeishuMessage>> _createMessages() {
  return <String, List<FeishuMessage>>{
    'linxiaowen': <FeishuMessage>[
      const FeishuMessage(
        text: '早呀，消息模块的改版方案我看完了，整体思路很清晰。',
        senderName: '林晓雯',
        avatarText: '林',
        avatarColor: FeishuColors.avatarBlue,
        timeLabel: '今天 10:12',
      ),
      const FeishuMessage(
        text: '谢谢！主要是把会话分组和未读筛选的入口重新梳理了一下。',
        isMe: true,
        read: true,
      ),
      const FeishuMessage(
        text: '嗯嗯，有个小建议：置顶会话的视觉可以再轻一点，别抢了未读的注意力。',
        senderName: '林晓雯',
        avatarText: '林',
        avatarColor: FeishuColors.avatarBlue,
      ),
      const FeishuMessage(
        text: '好的，我今天调整一版，晚点发你看看。',
        isMe: true,
        read: true,
      ),
      const FeishuMessage(
        text: '好的，我下午把方案发你',
        senderName: '林晓雯',
        avatarText: '林',
        avatarColor: FeishuColors.avatarBlue,
        reactions: <FeishuReaction>[FeishuReaction(Icons.thumb_up, 2)],
      ),
    ],
    'product-rd': <FeishuMessage>[
      const FeishuMessage(
        text: '新的组件库文档已更新，大家记得看一下：feishu.cn/docx/Button',
        senderName: '张伟',
        avatarText: '张',
        avatarColor: FeishuColors.avatarBlue,
        timeLabel: '今天 09:31',
      ),
      const FeishuMessage(
        text: '@陈默 帮忙确认一下 Button 和 Input 的默认尺寸规范。',
        senderName: '张伟',
        avatarText: '张',
        avatarColor: FeishuColors.avatarBlue,
      ),
      const FeishuMessage(
        text: '收到，我下午同步一版尺寸对照表。',
        isMe: true,
        read: true,
      ),
      const FeishuMessage(
        text: '另外设计稿我也放到群里了，大家可以直接评论。',
        senderName: '赵敏',
        avatarText: '赵',
        avatarColor: FeishuColors.avatarOrange,
        timeLabel: '今天 09:48',
      ),
      const FeishuMessage(
        text: '好的，辛苦赵敏。',
        senderName: '王工',
        avatarText: '王',
        avatarColor: FeishuColors.avatarIndigo,
        reactions: <FeishuReaction>[FeishuReaction(Icons.thumb_up, 5)],
      ),
    ],
    'design-review': <FeishuMessage>[
      const FeishuMessage(
        text: '新的评审稿已上传，重点是会话列表的信息层级和未读提示。',
        senderName: '苏晚',
        avatarText: '苏',
        avatarColor: FeishuColors.avatarPink,
        timeLabel: '今天 09:05',
      ),
      const FeishuMessage(
        text: '大家有空帮忙看一下，下午评审会上过一遍。',
        senderName: '苏晚',
        avatarText: '苏',
        avatarColor: FeishuColors.avatarPink,
      ),
    ],
    'zhouzihao': <FeishuMessage>[
      const FeishuMessage(
        text: '',
        senderName: '周子豪',
        avatarText: '周',
        avatarColor: FeishuColors.avatarOrange,
        timeLabel: '昨天 17:42',
        fileName: 'Q3 产品规划.pdf',
        fileSize: '2.4 MB',
      ),
      const FeishuMessage(
        text: '你先看一下，有疑问我们明天聊。',
        senderName: '周子豪',
        avatarText: '周',
        avatarColor: FeishuColors.avatarOrange,
      ),
    ],
    'feishu-assistant': <FeishuMessage>[
      const FeishuMessage(
        text: '欢迎使用飞书！这里会同步你的日程提醒、审批进度和待办事项。',
        senderName: '飞书助手',
        avatarText: '飞',
        avatarColor: FeishuColors.avatarBlue,
        timeLabel: '昨天',
      ),
    ],
    'frontend': <FeishuMessage>[
      const FeishuMessage(
        text: '新版 Flutter 引擎的渲染性能提升很明显，桌面端滚动帧率更稳了。',
        senderName: '李沐阳',
        avatarText: '李',
        avatarColor: FeishuColors.avatarCyan,
        timeLabel: '昨天 15:20',
      ),
      const FeishuMessage(
        text: '我们这边也测了一轮，低端机上效果不错。',
        senderName: '张敏',
        avatarText: '张',
        avatarColor: FeishuColors.avatarIndigo,
      ),
    ],
  };
}

Color _memberColor(String name) => switch (name) {
  '张伟' => FeishuColors.avatarBlue,
  '赵敏' => FeishuColors.avatarOrange,
  '李沐阳' => FeishuColors.avatarCyan,
  '孙悦' => FeishuColors.avatarPurple,
  '苏晚' => FeishuColors.avatarPink,
  '王工' => FeishuColors.avatarGreen,
  '张敏' => FeishuColors.avatarIndigo,
  _ => FeishuColors.avatarTeal,
};

String _initial(String value) =>
    value.isEmpty ? '?' : value.substring(0, 1);

List<FeishuMessage> _fallbackMessages(FeishuChat chat) {
  String text = chat.preview;
  String sender = chat.name;
  if (chat.isGroupLike && chat.kind != FeishuChatKind.bot) {
    final int split = text.indexOf(': ');
    if (split > 0) {
      sender = text.substring(0, split);
      text = text.substring(split + 2);
    }
  }
  if (chat.kind == FeishuChatKind.direct) {
    sender = chat.name;
  }
  return <FeishuMessage>[
    FeishuMessage(
      text: text,
      senderName: sender,
      avatarText: chat.kind == FeishuChatKind.direct
          ? chat.avatarText
          : _initial(sender),
      avatarColor: chat.kind == FeishuChatKind.direct
          ? chat.avatarColor
          : _memberColor(sender),
      timeLabel: chat.time,
    ),
  ];
}

/// A high-fidelity recreation of the Feishu desktop message list: app nav
/// rail, message-group rail, conversation list and the chat pane, built with
/// plain Flutter widgets (no image assets or third-party packages).
class FeishuChatPage extends StatefulWidget {
  const FeishuChatPage({super.key, this.viewId = 0});

  final int viewId;

  @override
  State<FeishuChatPage> createState() => _FeishuChatPageState();
}

class _FeishuChatPageState extends State<FeishuChatPage> {
  final GlobalKey<ScaffoldMessengerState> _messengerKey =
      GlobalKey<ScaffoldMessengerState>();
  final TextEditingController _searchController = TextEditingController();
  final FocusNode _searchFocus = FocusNode();
  final ScrollController _listScroll = ScrollController();
  final ScrollController _messageScroll = ScrollController();
  final TextEditingController _inputController = TextEditingController();

  late final List<FeishuChat> _chats;
  late final Map<String, List<FeishuMessage>> _messages;

  String _selectedId = 'linxiaowen';
  FeishuGroup _group = FeishuGroup.all;
  String _query = '';
  int _navIndex = 0;
  bool _groupsCollapsed = false;

  FeishuChat get _selectedChat => _chats.firstWhere(
    (FeishuChat chat) => chat.id == _selectedId,
    orElse: () => _chats.first,
  );

  int get _totalUnread =>
      _chats.fold<int>(0, (int sum, FeishuChat chat) => sum + chat.unread);

  @override
  void initState() {
    super.initState();
    _chats = _createChats();
    _messages = _createMessages();
    for (final FeishuChat chat in _chats) {
      _messages.putIfAbsent(chat.id, () => _fallbackMessages(chat));
    }
    _inputController.text = _selectedChat.draftText ?? '';
    _inputController.addListener(_onInputChanged);
    _scrollMessagesToBottom();
  }

  @override
  void dispose() {
    _searchController.dispose();
    _searchFocus.dispose();
    _listScroll.dispose();
    _messageScroll.dispose();
    _inputController
      ..removeListener(_onInputChanged)
      ..dispose();
    super.dispose();
  }

  void _toast(String message) {
    final ScaffoldMessengerState? messenger = _messengerKey.currentState;
    if (messenger == null) return;
    messenger
      ..hideCurrentSnackBar()
      ..showSnackBar(
        SnackBar(
          content: Text(message),
          duration: const Duration(milliseconds: 1400),
          behavior: SnackBarBehavior.floating,
          width: 320,
        ),
      );
  }

  void _onInputChanged() {
    final FeishuChat chat = _selectedChat;
    final String text = _inputController.text;
    final String? draft = text.trim().isEmpty ? null : text;
    if (chat.draftText == draft) return;
    setState(() => chat.draftText = draft);
  }

  void _selectChat(FeishuChat chat) {
    if (chat.id == _selectedId) return;
    setState(() {
      _selectedId = chat.id;
      chat.unread = 0;
    });
    final String draft = chat.draftText ?? '';
    _inputController.value = TextEditingValue(
      text: draft,
      selection: TextSelection.collapsed(offset: draft.length),
    );
    _scrollMessagesToBottom();
  }

  void _selectGroup(FeishuGroup group) {
    if (_group == group) return;
    setState(() => _group = group);
    if (_listScroll.hasClients) _listScroll.jumpTo(0);
  }

  void _selectNav(int index) {
    if (_navIndex == index) return;
    setState(() => _navIndex = index);
  }

  void _clearSearch() {
    _searchController.clear();
    setState(() => _query = '');
    _searchFocus.requestFocus();
  }

  void _sendMessage() {
    final String text = _inputController.text.trim();
    if (text.isEmpty) return;
    final FeishuChat chat = _selectedChat;
    final List<FeishuMessage> thread = _messages.putIfAbsent(
      chat.id,
      () => <FeishuMessage>[],
    );
    setState(() {
      thread.add(FeishuMessage(text: text, isMe: true, read: false));
      chat.draftText = null;
      chat.preview = chat.isGroupLike ? '我: $text' : text;
      chat.time = '刚刚';
      chat.unread = 0;
    });
    _inputController.clear();
    _scrollMessagesToBottom();
  }

  void _scrollMessagesToBottom() {
    WidgetsBinding.instance.addPostFrameCallback((_) {
      if (!mounted || !_messageScroll.hasClients) return;
      _messageScroll.jumpTo(_messageScroll.position.maxScrollExtent);
    });
  }

  int _countForGroup(FeishuGroup group) {
    return switch (group) {
      FeishuGroup.unread => _chats.where((FeishuChat c) => c.unread > 0).length,
      FeishuGroup.mention => _chats
          .where((FeishuChat c) => c.mentioned && c.unread > 0)
          .length,
      _ => 0,
    };
  }

  List<FeishuChat> _visibleChats() {
    final String query = _query.trim().toLowerCase();
    return _chats.where((FeishuChat chat) {
      if (!_group.accepts(chat)) return false;
      if (query.isEmpty) return true;
      final String draft = chat.draftText ?? '';
      return chat.name.toLowerCase().contains(query) ||
          chat.preview.toLowerCase().contains(query) ||
          draft.toLowerCase().contains(query);
    }).toList();
  }

  @override
  Widget build(BuildContext context) {
    return MaterialApp(
      title: '飞书聊天列表',
      debugShowCheckedModeBanner: false,
      scaffoldMessengerKey: _messengerKey,
      theme: ThemeData(
        useMaterial3: true,
        brightness: Brightness.light,
        fontFamily: 'Microsoft YaHei',
        fontFamilyFallback: const <String>[
          'Microsoft YaHei UI',
          'Segoe UI',
          'PingFang SC',
          'Noto Sans SC',
        ],
        colorScheme: ColorScheme.fromSeed(
          seedColor: FeishuColors.brand,
          brightness: Brightness.light,
        ),
        scaffoldBackgroundColor: Colors.white,
        splashFactory: NoSplash.splashFactory,
        highlightColor: Colors.transparent,
      ),
      home: WindowResizeBorder(
        viewId: widget.viewId,
        child: Scaffold(
          backgroundColor: Colors.white,
          body: Column(
            children: <Widget>[
              WindowTitleBar(
                viewId: widget.viewId,
                height: 40,
                backgroundColor: FeishuColors.navBg,
                iconColor: const Color(0xFF646A73),
                title: const Text(
                  '飞书',
                  style: TextStyle(
                    fontSize: 13,
                    color: Color(0xFF1F2329),
                    fontWeight: FontWeight.w600,
                  ),
                ),
              ),
              Expanded(
                child: CallbackShortcuts(
          bindings: <ShortcutActivator, VoidCallback>{
            const SingleActivator(LogicalKeyboardKey.keyK, control: true):
                () {
                  _searchFocus.requestFocus();
                },
          },
          child: Focus(
            autofocus: true,
            child: Row(
              crossAxisAlignment: CrossAxisAlignment.stretch,
              children: <Widget>[
                _NavRail(
                  activeIndex: _navIndex,
                  unreadCount: _totalUnread,
                  onSelect: _selectNav,
                  onPlaceholder: () => _toast('演示页仅实现「消息」模块'),
                ),
                Expanded(
                  child: _navIndex == 0
                      ? Row(
                          crossAxisAlignment: CrossAxisAlignment.stretch,
                          children: <Widget>[
                            if (!_groupsCollapsed)
                              _GroupRail(
                                selected: _group,
                                counts: <FeishuGroup, int>{
                                  for (final FeishuGroup g in FeishuGroup.values)
                                    g: _countForGroup(g),
                                },
                                onSelect: _selectGroup,
                                onCollapse: () =>
                                    setState(() => _groupsCollapsed = true),
                              ),
                            SizedBox(
                              width: 304,
                              child: _buildConversationColumn(),
                            ),
                            Expanded(child: _buildChatPane()),
                          ],
                        )
                      : _buildNavPlaceholder(),
                ),
              ],
            ),
          ),
                ),
              ),
            ],
          ),
        ),
      ),
    );
  }

  Widget _buildNavPlaceholder() {
    final _NavItem item = _navItems[_navIndex];
    return ColoredBox(
      color: const Color(0xFFF7F8FA),
      child: Center(
        child: Column(
          mainAxisSize: MainAxisSize.min,
          children: <Widget>[
            Icon(item.icon, size: 52, color: FeishuColors.placeholder),
            const SizedBox(height: 14),
            Text(
              '${item.label}模块暂未实现',
              style: const TextStyle(
                fontSize: 15,
                fontWeight: FontWeight.w500,
                color: FeishuColors.textSecondary,
              ),
            ),
            const SizedBox(height: 6),
            const Text(
              '本页面复刻了飞书桌面端的消息列表界面',
              style: TextStyle(fontSize: 12, color: FeishuColors.textTertiary),
            ),
          ],
        ),
      ),
    );
  }

  // ---------------------------------------------------------------------------
  // Conversation list column
  // ---------------------------------------------------------------------------

  Widget _buildConversationColumn() {
    return DecoratedBox(
      decoration: const BoxDecoration(
        color: Colors.white,
        border: Border(right: BorderSide(color: FeishuColors.border)),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: <Widget>[
          _buildListHeader(),
          Expanded(child: _buildListBody()),
        ],
      ),
    );
  }

  Widget _buildListHeader() {
    return SizedBox(
      height: 56,
      child: Padding(
        padding: EdgeInsets.fromLTRB(_groupsCollapsed ? 8 : 12, 0, 8, 0),
        child: Row(
          children: <Widget>[
            if (_groupsCollapsed)
              Padding(
                padding: const EdgeInsets.only(right: 4),
                child: _IconAction(
                  key: const ValueKey<String>('group-expand'),
                  icon: Icons.keyboard_double_arrow_right,
                  tooltip: '展开分组',
                  onTap: () => setState(() => _groupsCollapsed = false),
                ),
              ),
            Expanded(child: _buildSearchBox()),
            const SizedBox(width: 4),
            _IconAction(
              key: const ValueKey<String>('feishu-add'),
              icon: Icons.add,
              tooltip: '创建群组或发起会话',
              onTap: () => _toast('演示页：创建群组 / 发起会话'),
            ),
          ],
        ),
      ),
    );
  }

  Widget _buildSearchBox() {
    return AnimatedBuilder(
      animation: _searchFocus,
      builder: (BuildContext context, Widget? child) {
        final bool focused = _searchFocus.hasFocus;
        return Container(
          height: 34,
          padding: const EdgeInsets.symmetric(horizontal: 8),
          decoration: BoxDecoration(
            color: focused ? Colors.white : FeishuColors.searchBg,
            borderRadius: BorderRadius.circular(6),
            border: Border.all(
              color: focused ? FeishuColors.brand : Colors.transparent,
              width: 1.2,
            ),
          ),
          child: Row(
            children: <Widget>[
              Icon(
                Icons.search,
                size: 16,
                color: focused ? FeishuColors.brand : FeishuColors.textTertiary,
              ),
              const SizedBox(width: 6),
              Expanded(
                child: TextField(
                  key: const ValueKey<String>('feishu-search-field'),
                  controller: _searchController,
                  focusNode: _searchFocus,
                  onChanged: (String value) => setState(() => _query = value),
                  cursorColor: FeishuColors.brand,
                  cursorWidth: 1.5,
                  style: const TextStyle(
                    fontSize: 13,
                    height: 1.2,
                    color: FeishuColors.textPrimary,
                  ),
                  decoration: const InputDecoration(
                    isCollapsed: true,
                    border: InputBorder.none,
                    hintText: '搜索',
                    hintStyle: TextStyle(
                      fontSize: 13,
                      height: 1.2,
                      color: FeishuColors.textTertiary,
                    ),
                  ),
                ),
              ),
              if (_query.isNotEmpty)
                _HoverBuilder(
                  key: const ValueKey<String>('feishu-search-clear'),
                  onTap: _clearSearch,
                  builder: (BuildContext context, bool hovered) => Padding(
                    padding: const EdgeInsets.only(left: 4),
                    child: Icon(
                      Icons.cancel,
                      size: 15,
                      color: hovered
                          ? FeishuColors.textTertiary
                          : FeishuColors.placeholder,
                    ),
                  ),
                )
              else if (!focused)
                Container(
                  padding: const EdgeInsets.symmetric(
                    horizontal: 5,
                    vertical: 2,
                  ),
                  decoration: BoxDecoration(
                    color: Colors.white,
                    borderRadius: BorderRadius.circular(4),
                    border: Border.all(color: FeishuColors.border),
                  ),
                  child: const Text(
                    'Ctrl K',
                    style: TextStyle(
                      fontSize: 10,
                      height: 1.1,
                      color: FeishuColors.placeholder,
                    ),
                  ),
                ),
            ],
          ),
        );
      },
    );
  }

  Widget _buildListBody() {
    final List<FeishuChat> visible = _visibleChats();
    if (visible.isEmpty) {
      return Center(
        child: Column(
          mainAxisSize: MainAxisSize.min,
          children: <Widget>[
            const Icon(
              Icons.search_off_rounded,
              size: 40,
              color: FeishuColors.placeholder,
            ),
            const SizedBox(height: 10),
            Text(
              _query.trim().isNotEmpty ? '没有找到相关会话' : '暂无相关会话',
              style: const TextStyle(
                fontSize: 13,
                color: FeishuColors.textTertiary,
              ),
            ),
          ],
        ),
      );
    }

    final bool showPinnedSection =
        _group == FeishuGroup.all && _query.trim().isEmpty;
    final List<FeishuChat> pinned = showPinnedSection
        ? visible.where((FeishuChat c) => c.pinned).toList()
        : const <FeishuChat>[];
    final List<FeishuChat> rest = showPinnedSection
        ? visible.where((FeishuChat c) => !c.pinned).toList()
        : visible;

    return Scrollbar(
      controller: _listScroll,
      child: ListView(
        key: const ValueKey<String>('feishu-chat-list'),
        controller: _listScroll,
        padding: EdgeInsets.only(top: showPinnedSection ? 0 : 4, bottom: 12),
        children: <Widget>[
          if (pinned.isNotEmpty) ...<Widget>[
            const _SectionHeader(label: '置顶', icon: Icons.push_pin),
            for (final FeishuChat chat in pinned) _buildTile(chat),
            if (rest.isNotEmpty)
              const Padding(
                padding: EdgeInsets.fromLTRB(16, 4, 16, 6),
                child: Divider(height: 1, color: Color(0xFFF0F1F2)),
              ),
          ],
          for (final FeishuChat chat in rest) _buildTile(chat),
        ],
      ),
    );
  }

  Widget _buildTile(FeishuChat chat) {
    return _ConversationTile(
      key: ValueKey<String>('chat-${chat.id}'),
      chat: chat,
      selected: chat.id == _selectedId,
      onTap: () => _selectChat(chat),
    );
  }

  // ---------------------------------------------------------------------------
  // Chat pane
  // ---------------------------------------------------------------------------

  Widget _buildChatPane() {
    final FeishuChat chat = _selectedChat;
    return ColoredBox(
      color: FeishuColors.chatBg,
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: <Widget>[
          _buildChatHeader(chat),
          Expanded(child: _buildMessageList(chat)),
          _buildComposer(chat),
        ],
      ),
    );
  }

  Widget _buildChatHeader(FeishuChat chat) {
    return Container(
      height: 56,
      padding: const EdgeInsets.only(left: 20, right: 12),
      decoration: const BoxDecoration(
        color: Colors.white,
        border: Border(bottom: BorderSide(color: FeishuColors.border)),
      ),
      child: Row(
        children: <Widget>[
          Expanded(
            child: Row(
              children: <Widget>[
                Flexible(
                  child: Text(
                    chat.name,
                    key: const ValueKey<String>('chat-title'),
                    maxLines: 1,
                    overflow: TextOverflow.ellipsis,
                    style: const TextStyle(
                      fontSize: 17,
                      fontWeight: FontWeight.w600,
                      height: 1.2,
                      color: FeishuColors.textPrimary,
                    ),
                  ),
                ),
                if (chat.memberCount != null)
                  Padding(
                    padding: const EdgeInsets.only(left: 6),
                    child: Text(
                      '（${chat.memberCount}）',
                      style: const TextStyle(
                        fontSize: 13,
                        height: 1.2,
                        color: FeishuColors.textTertiary,
                      ),
                    ),
                  ),
                if (chat.tag != null)
                  Padding(
                    padding: const EdgeInsets.only(left: 6),
                    child: _TagChip(tag: chat.tag!),
                  ),
              ],
            ),
          ),
          _IconAction(
            key: const ValueKey<String>('header-search'),
            icon: Icons.search,
            tooltip: '搜索聊天记录',
            onTap: () => _toast('演示页：搜索聊天记录'),
          ),
          if (chat.kind == FeishuChatKind.direct ||
              chat.kind == FeishuChatKind.group)
            _IconAction(
              key: const ValueKey<String>('header-call'),
              icon: chat.isGroupLike
                  ? Icons.videocam_outlined
                  : Icons.phone_outlined,
              tooltip: chat.isGroupLike ? '发起视频会议' : '发起语音通话',
              onTap: () => _toast(
                chat.isGroupLike ? '演示页：发起视频会议' : '演示页：发起语音通话',
              ),
            ),
          _IconAction(
            key: const ValueKey<String>('header-more'),
            icon: Icons.more_horiz,
            tooltip: '更多',
            onTap: () => _toast('演示页：聊天设置'),
          ),
        ],
      ),
    );
  }

  Widget _buildMessageList(FeishuChat chat) {
    final List<FeishuMessage> thread =
        _messages[chat.id] ?? const <FeishuMessage>[];
    final List<Widget> items = <Widget>[];
    for (final FeishuMessage message in thread) {
      if (message.timeLabel != null) {
        items.add(
          Padding(
            padding: const EdgeInsets.only(top: 8, bottom: 12),
            child: Center(
              child: Text(
                message.timeLabel!,
                style: const TextStyle(
                  fontSize: 12,
                  height: 1.2,
                  color: FeishuColors.textTertiary,
                ),
              ),
            ),
          ),
        );
      }
      items.add(
        _MessageRow(
          chat: chat,
          message: message,
          showSenderName: chat.isGroupLike && !message.isMe,
        ),
      );
    }
    return Center(
      child: ConstrainedBox(
        constraints: const BoxConstraints(maxWidth: 860),
        child: Scrollbar(
          controller: _messageScroll,
          child: ListView(
            key: const ValueKey<String>('feishu-messages'),
            controller: _messageScroll,
            padding: const EdgeInsets.fromLTRB(20, 8, 20, 12),
            children: items,
          ),
        ),
      ),
    );
  }

  Widget _buildComposer(FeishuChat chat) {
    final bool canSend = _inputController.text.trim().isNotEmpty;
    return Container(
      padding: const EdgeInsets.fromLTRB(16, 8, 16, 12),
      decoration: const BoxDecoration(
        color: Colors.white,
        border: Border(top: BorderSide(color: FeishuColors.border)),
      ),
      child: Container(
        padding: const EdgeInsets.fromLTRB(10, 6, 10, 8),
        decoration: BoxDecoration(
          color: Colors.white,
          borderRadius: BorderRadius.circular(8),
          border: Border.all(color: FeishuColors.inputBorder),
        ),
        child: Column(
          mainAxisSize: MainAxisSize.min,
          crossAxisAlignment: CrossAxisAlignment.start,
          children: <Widget>[
            Row(
              children: <Widget>[
                _ComposerTool(
                  icon: Icons.emoji_emotions_outlined,
                  tooltip: '表情',
                  onTap: () => _toast('演示页：表情'),
                ),
                _ComposerTool(
                  icon: Icons.alternate_email,
                  tooltip: '提及他人',
                  onTap: () => _toast('演示页：提及他人'),
                ),
                _ComposerTool(
                  icon: Icons.image_outlined,
                  tooltip: '图片',
                  onTap: () => _toast('演示页：发送图片'),
                ),
                _ComposerTool(
                  icon: Icons.attach_file,
                  tooltip: '文件',
                  onTap: () => _toast('演示页：发送文件'),
                ),
                _ComposerTool(
                  icon: Icons.more_horiz,
                  tooltip: '更多',
                  onTap: () => _toast('演示页：更多'),
                ),
              ],
            ),
            const SizedBox(height: 2),
            TextField(
              key: const ValueKey<String>('feishu-input'),
              controller: _inputController,
              minLines: 2,
              maxLines: 4,
              textInputAction: TextInputAction.send,
              onSubmitted: (_) => _sendMessage(),
              cursorColor: FeishuColors.brand,
              cursorWidth: 1.5,
              style: const TextStyle(
                fontSize: 14,
                height: 1.5,
                color: FeishuColors.textPrimary,
              ),
              decoration: InputDecoration(
                isCollapsed: true,
                border: InputBorder.none,
                contentPadding: const EdgeInsets.symmetric(
                  horizontal: 4,
                  vertical: 4,
                ),
                hintText: '发送给 ${chat.name}',
                hintStyle: const TextStyle(
                  fontSize: 14,
                  height: 1.5,
                  color: FeishuColors.placeholder,
                ),
              ),
            ),
            const SizedBox(height: 4),
            Row(
              children: <Widget>[
                const Spacer(),
                _SendButton(
                  key: const ValueKey<String>('feishu-send'),
                  enabled: canSend,
                  onTap: _sendMessage,
                ),
              ],
            ),
          ],
        ),
      ),
    );
  }
}

// -----------------------------------------------------------------------------
// Shared building blocks
// -----------------------------------------------------------------------------

/// Tracks hover state and exposes it to [builder]; used by every clickable
/// surface so hover feedback matches the desktop client.
class _HoverBuilder extends StatefulWidget {
  const _HoverBuilder({
    super.key,
    required this.builder,
    this.onTap,
    this.cursor = SystemMouseCursors.click,
  });

  final Widget Function(BuildContext context, bool hovered) builder;
  final VoidCallback? onTap;
  final MouseCursor cursor;

  @override
  State<_HoverBuilder> createState() => _HoverBuilderState();
}

class _HoverBuilderState extends State<_HoverBuilder> {
  bool _hovered = false;

  @override
  Widget build(BuildContext context) {
    return MouseRegion(
      cursor: widget.cursor,
      onEnter: (_) {
        if (!_hovered) setState(() => _hovered = true);
      },
      onExit: (_) {
        if (_hovered) setState(() => _hovered = false);
      },
      child: GestureDetector(
        behavior: HitTestBehavior.opaque,
        onTap: widget.onTap,
        child: widget.builder(context, _hovered),
      ),
    );
  }
}

class _IconAction extends StatelessWidget {
  const _IconAction({
    super.key,
    required this.icon,
    required this.tooltip,
    this.onTap,
    this.size = 30,
    this.iconSize = 18,
    this.color = FeishuColors.textSecondary,
    this.hoverColor = FeishuColors.hoverStrong,
  });

  final IconData icon;
  final String tooltip;
  final VoidCallback? onTap;
  final double size;
  final double iconSize;
  final Color color;
  final Color hoverColor;

  @override
  Widget build(BuildContext context) {
    return _HoverBuilder(
      onTap: onTap,
      builder: (BuildContext context, bool hovered) => Tooltip(
        message: tooltip,
        waitDuration: const Duration(milliseconds: 500),
        child: Container(
          width: size,
          height: size,
          decoration: BoxDecoration(
            color: hovered && onTap != null ? hoverColor : Colors.transparent,
            borderRadius: BorderRadius.circular(6),
          ),
          alignment: Alignment.center,
          child: Icon(icon, size: iconSize, color: color),
        ),
      ),
    );
  }
}

class _Avatar extends StatelessWidget {
  const _Avatar({
    required this.size,
    required this.color,
    this.text,
    this.icon,
    this.radius,
  });

  final double size;
  final Color color;
  final String? text;
  final IconData? icon;
  final double? radius;

  @override
  Widget build(BuildContext context) {
    final double r = radius ?? size / 2;
    final String label = text ?? '';
    return Container(
      width: size,
      height: size,
      alignment: Alignment.center,
      decoration: BoxDecoration(
        borderRadius: BorderRadius.circular(r),
        gradient: LinearGradient(
          begin: Alignment.topLeft,
          end: Alignment.bottomRight,
          colors: <Color>[
            Color.lerp(color, Colors.white, 0.18)!,
            color,
          ],
        ),
      ),
      child: icon != null
          ? Icon(icon, size: size * 0.52, color: Colors.white)
          : Text(
              label,
              style: TextStyle(
                fontSize: size * (label.length > 1 ? 0.34 : 0.4),
                fontWeight: FontWeight.w600,
                height: 1.0,
                color: Colors.white,
              ),
            ),
    );
  }
}

class _ChatAvatar extends StatelessWidget {
  const _ChatAvatar({required this.chat, required this.size});

  final FeishuChat chat;
  final double size;

  @override
  Widget build(BuildContext context) {
    if (chat.tiles.isNotEmpty) {
      final double gap = size >= 36 ? 1.5 : 1.0;
      Widget tile(int index) {
        final FeishuAvatarSpec spec = chat.tiles[index % chat.tiles.length];
        return Expanded(
          child: ColoredBox(
            color: spec.color,
            child: Center(
              child: Text(
                spec.text,
                style: TextStyle(
                  fontSize: size * 0.22,
                  fontWeight: FontWeight.w500,
                  height: 1.0,
                  color: Colors.white,
                ),
              ),
            ),
          ),
        );
      }

      return ClipRRect(
        borderRadius: BorderRadius.circular(size * 0.2),
        child: SizedBox(
          width: size,
          height: size,
          child: ColoredBox(
            color: Colors.white,
            child: Column(
              children: <Widget>[
                Expanded(
                  child: Row(
                    children: <Widget>[
                      tile(0),
                      SizedBox(width: gap),
                      tile(1),
                    ],
                  ),
                ),
                SizedBox(height: gap),
                Expanded(
                  child: Row(
                    children: <Widget>[
                      tile(2),
                      SizedBox(width: gap),
                      tile(3),
                    ],
                  ),
                ),
              ],
            ),
          ),
        ),
      );
    }
    return _Avatar(
      size: size,
      color: chat.avatarColor,
      text: chat.avatarText.isEmpty ? null : chat.avatarText,
      icon: chat.avatarIcon,
      radius: size * 0.2,
    );
  }
}

class _TagChip extends StatelessWidget {
  const _TagChip({required this.tag});

  final FeishuTag tag;

  @override
  Widget build(BuildContext context) {
    return Container(
      height: 16,
      padding: const EdgeInsets.symmetric(horizontal: 4),
      alignment: Alignment.center,
      decoration: BoxDecoration(
        color: tag.background,
        borderRadius: BorderRadius.circular(3),
      ),
      child: Text(
        tag.label,
        style: TextStyle(
          fontSize: 10,
          fontWeight: FontWeight.w500,
          height: 1.0,
          color: tag.foreground,
        ),
      ),
    );
  }
}

class _CountBadge extends StatelessWidget {
  const _CountBadge({
    super.key,
    this.count,
    this.dot = false,
    this.height = 18,
    this.fontSize = 11,
  });

  final int? count;
  final bool dot;
  final double height;
  final double fontSize;

  @override
  Widget build(BuildContext context) {
    if (dot) {
      return Container(
        width: 8,
        height: 8,
        decoration: const BoxDecoration(
          color: FeishuColors.danger,
          shape: BoxShape.circle,
        ),
      );
    }
    final int value = count ?? 0;
    return Container(
      height: height,
      padding: EdgeInsets.symmetric(horizontal: height >= 18 ? 5 : 4),
      alignment: Alignment.center,
      decoration: BoxDecoration(
        color: FeishuColors.danger,
        borderRadius: BorderRadius.circular(height / 2),
      ),
      child: Text(
        value > 99 ? '99+' : '$value',
        style: TextStyle(
          fontSize: fontSize,
          fontWeight: FontWeight.w500,
          height: 1.0,
          color: Colors.white,
        ),
      ),
    );
  }
}

// -----------------------------------------------------------------------------
// Navigation rail
// -----------------------------------------------------------------------------

class _NavRail extends StatelessWidget {
  const _NavRail({
    required this.activeIndex,
    required this.unreadCount,
    required this.onSelect,
    required this.onPlaceholder,
  });

  final int activeIndex;
  final int unreadCount;
  final ValueChanged<int> onSelect;
  final VoidCallback onPlaceholder;

  @override
  Widget build(BuildContext context) {
    return Container(
      width: 64,
      decoration: const BoxDecoration(
        color: FeishuColors.navBg,
        border: Border(right: BorderSide(color: Color(0xFFE8E9EC))),
      ),
      child: Column(
        children: <Widget>[
          const SizedBox(height: 14),
          Tooltip(
            message: '陈默',
            waitDuration: const Duration(milliseconds: 500),
            child: _HoverBuilder(
              onTap: onPlaceholder,
              builder: (BuildContext context, bool hovered) => Stack(
                clipBehavior: Clip.none,
                children: <Widget>[
                  Opacity(
                    opacity: hovered ? 0.9 : 1.0,
                    child: const _Avatar(
                      size: 36,
                      color: FeishuColors.selfAvatar,
                      text: '陈',
                      radius: 10,
                    ),
                  ),
                  Positioned(
                    right: -1,
                    bottom: -1,
                    child: Container(
                      width: 11,
                      height: 11,
                      decoration: BoxDecoration(
                        color: FeishuColors.presence,
                        shape: BoxShape.circle,
                        border: Border.all(color: FeishuColors.navBg, width: 2),
                      ),
                    ),
                  ),
                ],
              ),
            ),
          ),
          const SizedBox(height: 14),
          for (int i = 0; i < _navItems.length; i++)
            _NavButton(
              key: ValueKey<String>('nav-$i'),
              item: _navItems[i],
              active: i == activeIndex,
              badge: i == 0 ? unreadCount : 0,
              onTap: () => onSelect(i),
            ),
          const Spacer(),
          _NavButton(
            key: const ValueKey<String>('nav-help'),
            item: const _NavItem('帮助', Icons.help_outline, Icons.help),
            active: false,
            badge: 0,
            onTap: onPlaceholder,
          ),
          _NavButton(
            key: const ValueKey<String>('nav-settings'),
            item: const _NavItem(
              '设置',
              Icons.settings_outlined,
              Icons.settings,
            ),
            active: false,
            badge: 0,
            onTap: onPlaceholder,
          ),
          const SizedBox(height: 10),
        ],
      ),
    );
  }
}

class _NavButton extends StatelessWidget {
  const _NavButton({
    super.key,
    required this.item,
    required this.active,
    required this.badge,
    required this.onTap,
  });

  final _NavItem item;
  final bool active;
  final int badge;
  final VoidCallback onTap;

  @override
  Widget build(BuildContext context) {
    return SizedBox(
      height: 46,
      child: Center(
        child: _HoverBuilder(
          onTap: onTap,
          builder: (BuildContext context, bool hovered) => Tooltip(
            message: item.label,
            waitDuration: const Duration(milliseconds: 500),
            child: Stack(
              clipBehavior: Clip.none,
              children: <Widget>[
                Container(
                  width: 38,
                  height: 38,
                  decoration: BoxDecoration(
                    color: active
                        ? FeishuColors.brandBgStrong
                        : hovered
                        ? const Color(0xFFE7E8EB)
                        : Colors.transparent,
                    borderRadius: BorderRadius.circular(10),
                  ),
                  alignment: Alignment.center,
                  child: Icon(
                    active ? item.activeIcon : item.icon,
                    size: 22,
                    color: active
                        ? FeishuColors.brand
                        : hovered
                        ? FeishuColors.textPrimary
                        : FeishuColors.textSecondary,
                  ),
                ),
                if (badge > 0)
                  Positioned(
                    right: -3,
                    top: -3,
                    child: _CountBadge(
                      key: const ValueKey<String>('nav-unread-badge'),
                      count: badge,
                      height: 16,
                      fontSize: 10,
                    ),
                  )
                else if (item.redDot)
                  Positioned(
                    right: 1,
                    top: 1,
                    child: Container(
                      width: 7,
                      height: 7,
                      decoration: const BoxDecoration(
                        color: FeishuColors.danger,
                        shape: BoxShape.circle,
                      ),
                    ),
                  ),
              ],
            ),
          ),
        ),
      ),
    );
  }
}

// -----------------------------------------------------------------------------
// Message-group rail
// -----------------------------------------------------------------------------

class _GroupRail extends StatelessWidget {
  const _GroupRail({
    required this.selected,
    required this.counts,
    required this.onSelect,
    required this.onCollapse,
  });

  final FeishuGroup selected;
  final Map<FeishuGroup, int> counts;
  final ValueChanged<FeishuGroup> onSelect;
  final VoidCallback onCollapse;

  @override
  Widget build(BuildContext context) {
    return Container(
      width: 108,
      decoration: const BoxDecoration(
        color: FeishuColors.railBg,
        border: Border(right: BorderSide(color: FeishuColors.border)),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: <Widget>[
          SizedBox(
            height: 48,
            child: Align(
              alignment: Alignment.centerLeft,
              child: Padding(
                padding: const EdgeInsets.only(left: 8),
                child: _IconAction(
                  key: const ValueKey<String>('group-collapse'),
                  icon: Icons.keyboard_double_arrow_left,
                  tooltip: '隐藏分组',
                  onTap: onCollapse,
                  size: 28,
                  iconSize: 17,
                  color: FeishuColors.textTertiary,
                  hoverColor: const Color(0xFFE7E8EB),
                ),
              ),
            ),
          ),
          Expanded(
            child: ListView(
              padding: const EdgeInsets.fromLTRB(8, 2, 8, 8),
              children: <Widget>[
                for (final FeishuGroup group in FeishuGroup.values)
                  Padding(
                    padding: const EdgeInsets.symmetric(vertical: 1),
                    child: _GroupTile(
                      key: ValueKey<String>('group-${group.name}'),
                      group: group,
                      count: counts[group] ?? 0,
                      selected: group == selected,
                      onTap: () => onSelect(group),
                    ),
                  ),
              ],
            ),
          ),
        ],
      ),
    );
  }
}

class _GroupTile extends StatelessWidget {
  const _GroupTile({
    super.key,
    required this.group,
    required this.count,
    required this.selected,
    required this.onTap,
  });

  final FeishuGroup group;
  final int count;
  final bool selected;
  final VoidCallback onTap;

  @override
  Widget build(BuildContext context) {
    return _HoverBuilder(
      onTap: onTap,
      builder: (BuildContext context, bool hovered) => Container(
        height: 38,
        padding: const EdgeInsets.symmetric(horizontal: 8),
        decoration: BoxDecoration(
          color: selected
              ? FeishuColors.brandBg
              : hovered
              ? const Color(0xFFE9EAED)
              : Colors.transparent,
          borderRadius: BorderRadius.circular(8),
        ),
        child: Row(
          children: <Widget>[
            Icon(
              group.icon,
              size: 16,
              color: selected ? FeishuColors.brand : FeishuColors.textSecondary,
            ),
            const SizedBox(width: 6),
            Expanded(
              child: Text(
                group.label,
                maxLines: 1,
                softWrap: false,
                overflow: TextOverflow.clip,
                style: TextStyle(
                  fontSize: 13,
                  fontWeight: selected ? FontWeight.w600 : FontWeight.w500,
                  height: 1.2,
                  color: selected
                      ? FeishuColors.brand
                      : FeishuColors.textPrimary,
                ),
              ),
            ),
            if (count > 0)
              Padding(
                padding: const EdgeInsets.only(left: 2),
                child: Text(
                  count > 99 ? '99+' : '$count',
                  key: ValueKey<String>('group-count-${group.name}'),
                  style: const TextStyle(
                    fontSize: 11,
                    fontWeight: FontWeight.w600,
                    height: 1.1,
                    color: FeishuColors.danger,
                  ),
                ),
              ),
          ],
        ),
      ),
    );
  }
}

// -----------------------------------------------------------------------------
// Conversation list
// -----------------------------------------------------------------------------

class _SectionHeader extends StatelessWidget {
  const _SectionHeader({required this.label, required this.icon});

  final String label;
  final IconData icon;

  @override
  Widget build(BuildContext context) {
    return SizedBox(
      height: 30,
      child: Padding(
        padding: const EdgeInsets.symmetric(horizontal: 14),
        child: Row(
          children: <Widget>[
            Icon(icon, size: 12, color: FeishuColors.textTertiary),
            const SizedBox(width: 4),
            Text(
              label,
              style: const TextStyle(
                fontSize: 12,
                height: 1.2,
                color: FeishuColors.textTertiary,
              ),
            ),
          ],
        ),
      ),
    );
  }
}

class _ConversationTile extends StatelessWidget {
  const _ConversationTile({
    super.key,
    required this.chat,
    required this.selected,
    required this.onTap,
  });

  final FeishuChat chat;
  final bool selected;
  final VoidCallback onTap;

  @override
  Widget build(BuildContext context) {
    return _HoverBuilder(
      onTap: onTap,
      builder: (BuildContext context, bool hovered) => Container(
        height: 72,
        padding: const EdgeInsets.symmetric(horizontal: 12),
        decoration: BoxDecoration(
          color: selected
              ? FeishuColors.selected
              : hovered
              ? FeishuColors.hover
              : Colors.transparent,
        ),
        child: Row(
          children: <Widget>[
            _ChatAvatar(chat: chat, size: 40),
            const SizedBox(width: 10),
            Expanded(
              child: Column(
                mainAxisAlignment: MainAxisAlignment.center,
                crossAxisAlignment: CrossAxisAlignment.start,
                children: <Widget>[
                  Row(
                    children: <Widget>[
                      Expanded(
                        child: Row(
                          children: <Widget>[
                            Flexible(
                              child: Text(
                                chat.name,
                                maxLines: 1,
                                overflow: TextOverflow.ellipsis,
                                style: const TextStyle(
                                  fontSize: 14,
                                  fontWeight: FontWeight.w500,
                                  height: 1.25,
                                  color: FeishuColors.textPrimary,
                                ),
                              ),
                            ),
                            if (chat.tag != null)
                              Padding(
                                padding: const EdgeInsets.only(left: 5),
                                child: _TagChip(tag: chat.tag!),
                              ),
                          ],
                        ),
                      ),
                      const SizedBox(width: 6),
                      Text(
                        chat.time,
                        style: const TextStyle(
                          fontSize: 12,
                          height: 1.2,
                          color: FeishuColors.textTertiary,
                        ),
                      ),
                    ],
                  ),
                  const SizedBox(height: 3),
                  Row(
                    children: <Widget>[
                      Expanded(child: _PreviewText(chat: chat)),
                      if (chat.muted)
                        const Padding(
                          padding: EdgeInsets.only(left: 4),
                          child: Icon(
                            Icons.notifications_off_outlined,
                            size: 14,
                            color: FeishuColors.placeholder,
                          ),
                        ),
                      if (chat.unread > 0)
                        Padding(
                          padding: const EdgeInsets.only(left: 6),
                          child: chat.muted
                              ? const _CountBadge(dot: true)
                              : _CountBadge(
                                  key: ValueKey<String>('unread-${chat.id}'),
                                  count: chat.unread,
                                ),
                        ),
                    ],
                  ),
                ],
              ),
            ),
          ],
        ),
      ),
    );
  }
}

class _PreviewText extends StatelessWidget {
  const _PreviewText({required this.chat});

  final FeishuChat chat;

  static const TextStyle _base = TextStyle(
    fontSize: 13,
    height: 1.35,
    color: FeishuColors.textTertiary,
  );
  static const TextStyle _highlight = TextStyle(
    fontSize: 13,
    height: 1.35,
    color: FeishuColors.danger,
  );

  @override
  Widget build(BuildContext context) {
    final List<InlineSpan> spans = <InlineSpan>[];
    if (chat.hasDraft) {
      spans.add(const TextSpan(text: '[草稿] ', style: _highlight));
      spans.add(TextSpan(text: chat.draftText!.replaceAll('\n', ' ')));
    } else if (chat.mentioned && chat.unread > 0) {
      spans.add(const TextSpan(text: '[有人@我] ', style: _highlight));
      spans.add(TextSpan(text: chat.preview));
    } else {
      spans.add(TextSpan(text: chat.preview));
    }
    return Text.rich(
      TextSpan(style: _base, children: spans),
      maxLines: 1,
      overflow: TextOverflow.ellipsis,
    );
  }
}

// -----------------------------------------------------------------------------
// Chat pane pieces
// -----------------------------------------------------------------------------

class _MessageRow extends StatelessWidget {
  const _MessageRow({
    required this.chat,
    required this.message,
    required this.showSenderName,
  });

  final FeishuChat chat;
  final FeishuMessage message;
  final bool showSenderName;

  @override
  Widget build(BuildContext context) {
    final FeishuMessage m = message;
    final Widget avatar = _Avatar(
      size: 32,
      color: m.isMe ? FeishuColors.selfAvatar : m.avatarColor,
      text: m.isMe
          ? '陈'
          : (m.avatarText.isNotEmpty ? m.avatarText : _initial(m.senderName)),
      radius: 8,
    );
    final Widget content = Column(
      crossAxisAlignment: m.isMe
          ? CrossAxisAlignment.end
          : CrossAxisAlignment.start,
      children: <Widget>[
        if (showSenderName && m.senderName.isNotEmpty)
          Padding(
            padding: const EdgeInsets.only(left: 2, bottom: 4),
            child: Text(
              m.senderName,
              style: const TextStyle(
                fontSize: 12,
                height: 1.2,
                color: FeishuColors.textTertiary,
              ),
            ),
          ),
        _MessageBubble(message: m),
        if (m.reactions.isNotEmpty)
          Padding(
            padding: const EdgeInsets.only(top: 6),
            child: Wrap(
              spacing: 6,
              children: <Widget>[
                for (final FeishuReaction reaction in m.reactions)
                  _ReactionChip(reaction: reaction),
              ],
            ),
          ),
        if (m.isMe && m.read && !chat.isGroupLike)
          const Padding(
            padding: EdgeInsets.only(top: 4, right: 2),
            child: Text(
              '已读',
              style: TextStyle(
                fontSize: 11,
                height: 1.2,
                color: FeishuColors.textTertiary,
              ),
            ),
          ),
      ],
    );

    return Padding(
      padding: const EdgeInsets.only(bottom: 14),
      child: Row(
        mainAxisAlignment: m.isMe
            ? MainAxisAlignment.end
            : MainAxisAlignment.start,
        crossAxisAlignment: CrossAxisAlignment.start,
        children: m.isMe
            ? <Widget>[
                Flexible(child: content),
                const SizedBox(width: 8),
                avatar,
              ]
            : <Widget>[
                avatar,
                const SizedBox(width: 8),
                Flexible(child: content),
              ],
      ),
    );
  }
}

class _MessageBubble extends StatelessWidget {
  const _MessageBubble({required this.message});

  final FeishuMessage message;

  @override
  Widget build(BuildContext context) {
    if (message.fileName != null) {
      return _FileBubble(message: message);
    }
    final bool isMe = message.isMe;
    return ConstrainedBox(
      constraints: const BoxConstraints(maxWidth: 560),
      child: Container(
        padding: const EdgeInsets.symmetric(horizontal: 12, vertical: 9),
        decoration: BoxDecoration(
          color: isMe ? FeishuColors.outgoingBubble : Colors.white,
          borderRadius: BorderRadius.only(
            topLeft: Radius.circular(isMe ? 10 : 3),
            topRight: Radius.circular(isMe ? 3 : 10),
            bottomLeft: const Radius.circular(10),
            bottomRight: const Radius.circular(10),
          ),
        ),
        child: Text(
          message.text,
          style: const TextStyle(
            fontSize: 14,
            height: 1.5,
            color: FeishuColors.textPrimary,
          ),
        ),
      ),
    );
  }
}

class _FileBubble extends StatelessWidget {
  const _FileBubble({required this.message});

  final FeishuMessage message;

  @override
  Widget build(BuildContext context) {
    return Container(
      width: 260,
      padding: const EdgeInsets.all(10),
      decoration: BoxDecoration(
        color: Colors.white,
        borderRadius: BorderRadius.circular(10),
      ),
      child: Row(
        children: <Widget>[
          Container(
            width: 40,
            height: 40,
            decoration: BoxDecoration(
              color: FeishuColors.brand,
              borderRadius: BorderRadius.circular(8),
            ),
            alignment: Alignment.center,
            child: const Icon(
              Icons.description_outlined,
              size: 22,
              color: Colors.white,
            ),
          ),
          const SizedBox(width: 10),
          Expanded(
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: <Widget>[
                Text(
                  message.fileName!,
                  maxLines: 1,
                  overflow: TextOverflow.ellipsis,
                  style: const TextStyle(
                    fontSize: 14,
                    fontWeight: FontWeight.w500,
                    height: 1.3,
                    color: FeishuColors.textPrimary,
                  ),
                ),
                const SizedBox(height: 3),
                Text(
                  message.fileSize ?? '',
                  style: const TextStyle(
                    fontSize: 12,
                    height: 1.2,
                    color: FeishuColors.textTertiary,
                  ),
                ),
              ],
            ),
          ),
        ],
      ),
    );
  }
}

class _ReactionChip extends StatelessWidget {
  const _ReactionChip({required this.reaction});

  final FeishuReaction reaction;

  @override
  Widget build(BuildContext context) {
    return Container(
      height: 22,
      padding: const EdgeInsets.symmetric(horizontal: 7),
      decoration: BoxDecoration(
        color: Colors.white,
        borderRadius: BorderRadius.circular(11),
        border: Border.all(color: FeishuColors.border),
      ),
      child: Row(
        mainAxisSize: MainAxisSize.min,
        children: <Widget>[
          Icon(reaction.icon, size: 12, color: FeishuColors.brand),
          const SizedBox(width: 4),
          Text(
            '${reaction.count}',
            style: const TextStyle(
              fontSize: 12,
              height: 1.0,
              color: FeishuColors.textSecondary,
            ),
          ),
        ],
      ),
    );
  }
}

class _ComposerTool extends StatelessWidget {
  const _ComposerTool({
    required this.icon,
    required this.tooltip,
    required this.onTap,
  });

  final IconData icon;
  final String tooltip;
  final VoidCallback onTap;

  @override
  Widget build(BuildContext context) {
    return _HoverBuilder(
      onTap: onTap,
      builder: (BuildContext context, bool hovered) => Tooltip(
        message: tooltip,
        waitDuration: const Duration(milliseconds: 500),
        child: Container(
          width: 28,
          height: 28,
          margin: const EdgeInsets.only(right: 2),
          decoration: BoxDecoration(
            color: hovered ? FeishuColors.hover : Colors.transparent,
            borderRadius: BorderRadius.circular(6),
          ),
          alignment: Alignment.center,
          child: Icon(
            icon,
            size: 18,
            color: hovered ? FeishuColors.textPrimary : FeishuColors.textSecondary,
          ),
        ),
      ),
    );
  }
}

class _SendButton extends StatelessWidget {
  const _SendButton({
    super.key,
    required this.enabled,
    required this.onTap,
  });

  final bool enabled;
  final VoidCallback onTap;

  @override
  Widget build(BuildContext context) {
    return _HoverBuilder(
      onTap: enabled ? onTap : null,
      cursor: enabled ? SystemMouseCursors.click : SystemMouseCursors.basic,
      builder: (BuildContext context, bool hovered) => Container(
        height: 30,
        padding: const EdgeInsets.symmetric(horizontal: 18),
        alignment: Alignment.center,
        decoration: BoxDecoration(
          color: enabled
              ? (hovered ? FeishuColors.brandHover : FeishuColors.brand)
              : FeishuColors.disabledBg,
          borderRadius: BorderRadius.circular(6),
        ),
        child: Text(
          '发送',
          style: TextStyle(
            fontSize: 13,
            fontWeight: FontWeight.w500,
            height: 1.1,
            color: enabled ? Colors.white : FeishuColors.placeholder,
          ),
        ),
      ),
    );
  }
}
