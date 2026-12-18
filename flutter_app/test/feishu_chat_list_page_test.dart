import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:material_ui/material_ui.dart';

import 'package:flutter_app/feishu_chat_list_page.dart';

void main() {
  Future<void> pumpFeishu(WidgetTester tester) async {
    tester.view.physicalSize = const Size(1280, 800);
    tester.view.devicePixelRatio = 1.0;
    addTearDown(tester.view.resetPhysicalSize);
    addTearDown(tester.view.resetDevicePixelRatio);
    await tester.pumpWidget(const FeishuChatPage(viewId: 1));
    await tester.pumpAndSettle();
  }

  String chatTitle(WidgetTester tester) => tester
      .widget<Text>(find.byKey(const ValueKey<String>('chat-title')))
      .data!;

  Finder inMessages(String text) => find.descendant(
    of: find.byKey(const ValueKey<String>('feishu-messages')),
    matching: find.textContaining(text),
  );

  Finder inTile(String chatId, String text) => find.descendant(
    of: find.byKey(ValueKey<String>('chat-$chatId')),
    matching: find.byWidgetPredicate(
      (Widget widget) =>
          widget is Text &&
          (widget.data ?? widget.textSpan?.toPlainText() ?? '').contains(text),
    ),
  );

  String groupCount(WidgetTester tester, String group) => tester
      .widget<Text>(find.byKey(ValueKey<String>('group-count-$group')))
      .data!;

  testWidgets('renders nav rail, message groups, pinned chats and badges', (
    WidgetTester tester,
  ) async {
    await pumpFeishu(tester);

    expect(chatTitle(tester), '林晓雯');
    expect(find.text('置顶'), findsOneWidget);
    expect(find.byKey(const ValueKey<String>('feishu-search-field')), findsOneWidget);
    expect(find.byKey(const ValueKey<String>('feishu-input')), findsOneWidget);

    // Individual conversations, group avatars, bot / service / external tags.
    expect(find.byKey(const ValueKey<String>('chat-linxiaowen')), findsOneWidget);
    expect(find.byKey(const ValueKey<String>('chat-product-rd')), findsOneWidget);
    expect(find.byKey(const ValueKey<String>('chat-design-review')), findsOneWidget);
    expect(find.byKey(const ValueKey<String>('chat-feishu-assistant')), findsOneWidget);
    expect(find.byKey(const ValueKey<String>('chat-hr')), findsOneWidget);
    expect(find.text('机器人'), findsWidgets);
    expect(find.text('服务台'), findsOneWidget);

    // Unread badges: count badges, 99+ caps and the muted red dot.
    expect(
      find.descendant(
        of: find.byKey(const ValueKey<String>('unread-product-rd')),
        matching: find.text('12'),
      ),
      findsOneWidget,
    );
    expect(find.byKey(const ValueKey<String>('unread-design-review')), findsOneWidget);
    // Muted chats show a red dot instead of a number badge.
    expect(find.byKey(const ValueKey<String>('unread-frontend')), findsNothing);
    expect(find.byKey(const ValueKey<String>('unread-market')), findsNothing);
    expect(
      find.descendant(
        of: find.byKey(const ValueKey<String>('nav-unread-badge')),
        matching: find.text('99+'),
      ),
      findsOneWidget,
    );

    // "有人@我" and draft previews.
    expect(inTile('product-rd', '[有人@我]'), findsOneWidget);
    expect(inTile('design-review', '[草稿]'), findsOneWidget);

    // Message-group rail with live unread counts.
    for (final FeishuGroup group in FeishuGroup.values) {
      expect(find.byKey(ValueKey<String>('group-${group.name}')), findsOneWidget);
    }
    expect(groupCount(tester, 'unread'), '6');
    expect(groupCount(tester, 'mention'), '1');

    // The tail of the list is lazily built; scrolling reveals the external tag.
    await tester.drag(
      find.byKey(const ValueKey<String>('feishu-chat-list')),
      const Offset(0, -900),
    );
    await tester.pumpAndSettle();
    expect(find.byKey(const ValueKey<String>('chat-partner')), findsOneWidget);
    expect(find.text('外部'), findsOneWidget);
  });

  testWidgets('selecting a chat opens it and clears its unread badge', (
    WidgetTester tester,
  ) async {
    await pumpFeishu(tester);

    await tester.tap(find.byKey(const ValueKey<String>('chat-product-rd')));
    await tester.pumpAndSettle();

    expect(chatTitle(tester), '产品研发部');
    expect(find.text('（28）'), findsOneWidget);
    expect(inMessages('新的组件库文档已更新'), findsOneWidget);
    expect(inMessages('帮忙确认一下 Button 和 Input'), findsOneWidget);
    expect(find.byKey(const ValueKey<String>('unread-product-rd')), findsNothing);
    expect(groupCount(tester, 'unread'), '5');
    // No unread mentions remain, so the "@我" group badge disappears.
    expect(find.byKey(const ValueKey<String>('group-count-mention')), findsNothing);

    // Selecting a self message thread shows the read receipt and file card.
    await tester.tap(find.byKey(const ValueKey<String>('chat-zhouzihao')));
    await tester.pumpAndSettle();
    expect(chatTitle(tester), '周子豪');
    expect(inMessages('Q3 产品规划.pdf'), findsOneWidget);
  });

  testWidgets('search filters conversations, supports Ctrl+K and empty state', (
    WidgetTester tester,
  ) async {
    await pumpFeishu(tester);

    // Ctrl+K focuses the search field.
    await tester.sendKeyDownEvent(LogicalKeyboardKey.controlLeft);
    await tester.sendKeyEvent(LogicalKeyboardKey.keyK);
    await tester.sendKeyUpEvent(LogicalKeyboardKey.controlLeft);
    await tester.pump();
    expect(
      tester
          .widget<TextField>(
            find.byKey(const ValueKey<String>('feishu-search-field')),
          )
          .focusNode!
          .hasFocus,
      isTrue,
    );

    await tester.enterText(
      find.byKey(const ValueKey<String>('feishu-search-field')),
      '设计',
    );
    await tester.pump();
    expect(find.byKey(const ValueKey<String>('chat-design-review')), findsOneWidget);
    expect(find.byKey(const ValueKey<String>('chat-linxiaowen')), findsNothing);
    expect(find.text('置顶'), findsNothing);
    // The chat pane keeps showing the previously selected conversation.
    expect(chatTitle(tester), '林晓雯');

    await tester.enterText(
      find.byKey(const ValueKey<String>('feishu-search-field')),
      '不存在的会话',
    );
    await tester.pump();
    expect(find.text('没有找到相关会话'), findsOneWidget);

    await tester.tap(find.byKey(const ValueKey<String>('feishu-search-clear')));
    await tester.pump();
    expect(find.byKey(const ValueKey<String>('chat-linxiaowen')), findsOneWidget);
    expect(find.text('置顶'), findsOneWidget);
  });

  testWidgets('message groups narrow the list by unread, mention, type and mute', (
    WidgetTester tester,
  ) async {
    await pumpFeishu(tester);

    Future<void> tapGroup(String name) async {
      await tester.tap(find.byKey(ValueKey<String>('group-$name')));
      await tester.pump();
    }

    await tapGroup('unread');
    expect(find.byKey(const ValueKey<String>('chat-product-rd')), findsOneWidget);
    expect(find.byKey(const ValueKey<String>('chat-design-review')), findsOneWidget);
    expect(find.byKey(const ValueKey<String>('chat-linxiaowen')), findsNothing);
    expect(find.byKey(const ValueKey<String>('chat-feishu-assistant')), findsNothing);
    expect(find.text('置顶'), findsNothing);

    await tapGroup('mention');
    expect(find.byKey(const ValueKey<String>('chat-product-rd')), findsOneWidget);
    expect(find.byKey(const ValueKey<String>('chat-design-review')), findsNothing);

    await tapGroup('group');
    expect(find.byKey(const ValueKey<String>('chat-product-rd')), findsOneWidget);
    expect(find.byKey(const ValueKey<String>('chat-design-review')), findsOneWidget);
    expect(find.byKey(const ValueKey<String>('chat-linxiaowen')), findsNothing);
    expect(find.byKey(const ValueKey<String>('chat-feishu-assistant')), findsNothing);
    expect(find.byKey(const ValueKey<String>('chat-topic-launch')), findsNothing);

    await tapGroup('topic');
    expect(find.byKey(const ValueKey<String>('chat-topic-launch')), findsOneWidget);
    expect(find.byKey(const ValueKey<String>('chat-product-rd')), findsNothing);

    await tapGroup('bot');
    expect(find.byKey(const ValueKey<String>('chat-feishu-assistant')), findsOneWidget);
    expect(find.byKey(const ValueKey<String>('chat-hr')), findsOneWidget);
    expect(find.byKey(const ValueKey<String>('chat-product-rd')), findsNothing);

    await tapGroup('muted');
    expect(find.byKey(const ValueKey<String>('chat-frontend')), findsOneWidget);
    expect(find.byKey(const ValueKey<String>('chat-market')), findsOneWidget);
    expect(find.byKey(const ValueKey<String>('chat-product-rd')), findsNothing);

    await tapGroup('direct');
    expect(find.byKey(const ValueKey<String>('chat-linxiaowen')), findsOneWidget);
    expect(find.byKey(const ValueKey<String>('chat-zhouzihao')), findsOneWidget);
    expect(find.byKey(const ValueKey<String>('chat-product-rd')), findsNothing);

    await tapGroup('all');
    expect(find.text('置顶'), findsOneWidget);
    expect(find.byKey(const ValueKey<String>('chat-linxiaowen')), findsOneWidget);
    expect(find.byKey(const ValueKey<String>('chat-product-rd')), findsOneWidget);
  });

  testWidgets('typing mirrors a draft into the list and sending appends a bubble', (
    WidgetTester tester,
  ) async {
    await pumpFeishu(tester);

    await tester.enterText(
      find.byKey(const ValueKey<String>('feishu-input')),
      '收到，我下午看一下',
    );
    await tester.pump();
    expect(inTile('linxiaowen', '[草稿]'), findsOneWidget);
    expect(inTile('linxiaowen', '收到，我下午看一下'), findsOneWidget);

    await tester.tap(find.byKey(const ValueKey<String>('feishu-send')));
    await tester.pumpAndSettle();

    expect(
      tester
          .widget<TextField>(find.byKey(const ValueKey<String>('feishu-input')))
          .controller!
          .text,
      isEmpty,
    );
    expect(inMessages('收到，我下午看一下'), findsOneWidget);
    expect(inTile('linxiaowen', '收到，我下午看一下'), findsOneWidget);
    expect(inTile('linxiaowen', '[草稿]'), findsNothing);

    // A chat with an existing draft pre-fills the composer; sending clears it.
    await tester.tap(find.byKey(const ValueKey<String>('chat-design-review')));
    await tester.pumpAndSettle();
    expect(chatTitle(tester), '设计评审群');
    expect(
      tester
          .widget<TextField>(find.byKey(const ValueKey<String>('feishu-input')))
          .controller!
          .text,
      '我觉得这个方案可以再简化一下交互流程',
    );
    expect(inMessages('新的评审稿已上传'), findsOneWidget);

    await tester.tap(find.byKey(const ValueKey<String>('feishu-send')));
    await tester.pumpAndSettle();
    expect(inTile('design-review', '[草稿]'), findsNothing);
    // Group previews prefix own messages with "我:".
    expect(inTile('design-review', '我: 我觉得这个方案可以再简化一下交互流程'), findsOneWidget);
    expect(inMessages('我觉得这个方案可以再简化一下交互流程'), findsOneWidget);
  });

  testWidgets('the message-group rail can be collapsed and expanded', (
    WidgetTester tester,
  ) async {
    await pumpFeishu(tester);

    await tester.tap(find.byKey(const ValueKey<String>('group-collapse')));
    await tester.pump();
    expect(find.byKey(const ValueKey<String>('group-all')), findsNothing);
    expect(find.byKey(const ValueKey<String>('group-expand')), findsOneWidget);
    // Chat list stays fully usable while groups are hidden.
    expect(find.byKey(const ValueKey<String>('chat-linxiaowen')), findsOneWidget);

    await tester.tap(find.byKey(const ValueKey<String>('group-expand')));
    await tester.pump();
    expect(find.byKey(const ValueKey<String>('group-all')), findsOneWidget);
    expect(find.byKey(const ValueKey<String>('group-expand')), findsNothing);
  });

  testWidgets('nav rail switches to a placeholder and back to messages', (
    WidgetTester tester,
  ) async {
    await pumpFeishu(tester);

    await tester.tap(find.byKey(const ValueKey<String>('nav-1')));
    await tester.pumpAndSettle();
    expect(find.text('视频会议模块暂未实现'), findsOneWidget);
    expect(find.byKey(const ValueKey<String>('chat-linxiaowen')), findsNothing);

    await tester.tap(find.byKey(const ValueKey<String>('nav-0')));
    await tester.pumpAndSettle();
    expect(find.byKey(const ValueKey<String>('chat-linxiaowen')), findsOneWidget);
    expect(chatTitle(tester), '林晓雯');
  });
}
