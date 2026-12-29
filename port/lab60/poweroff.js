'use strict';
'require view';
'require rpc';
'require ui';
'require uci';
'require q10layout as q';

const requestPoweroff = rpc.declare({
    object: 'q10-shutdown',
    method: 'poweroff',
    params: ['confirm'],
    expect: { '': {} }
});

return view.extend({
    handleSave: null,
    handleSaveApply: null,
    handleReset: null,

    load() {
        return L.resolveDefault(uci.changes(), {});
    },

    render(changes) {
        const contents = [
            E('p', {}, '关机后，Wi-Fi、USB 和蜂窝网络会断开。')
        ];
        if (Object.keys(changes || {}).length)
            contents.push(E('p', { class: 'alert-message warning' }, '还有未应用的配置，请先处理。'));

        contents.push(E('button', {
            type: 'button',
            class: 'cbi-button cbi-button-action important',
            click: () => this.confirmPoweroff()
        }, '关机'));

        return q.page('关机', [q.panel('关闭设备', contents)]);
    },

    confirmPoweroff() {
        const cancel = E('button', {
            type: 'button',
            class: 'btn',
            click: () => ui.hideModal()
        }, '取消');
        const confirm = E('button', {
            type: 'button',
            class: 'btn cbi-button-negative'
        }, '确认关机');

        confirm.addEventListener('click', async () => {
            if (confirm.disabled)
                return;
            confirm.disabled = cancel.disabled = true;
            try {
                const reply = await requestPoweroff('poweroff');
                if (!reply.ok)
                    throw new Error(reply.error || '未能提交关机请求。');
                ui.showModal('关机请求已提交', [
                    E('p', {}, '设备将断开连接。需要重新使用时，请在设备上开机。'),
                    E('div', { class: 'right' }, [
                        E('button', { type: 'button', class: 'btn', click: () => ui.hideModal() }, '关闭提示')
                    ])
                ]);
            } catch (error) {
                ui.addNotification(null, E('p', {}, error.message || '未收到关机确认，请检查设备状态。'));
                confirm.disabled = cancel.disabled = false;
            }
        });

        ui.showModal('确认关机？', [
            E('p', {}, '关机会中断正在使用 Q10 的连接。'),
            E('div', { class: 'right' }, [cancel, ' ', confirm])
        ]);
    }
});
