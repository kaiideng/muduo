// 全局变量
let priorityChart = null;
let trafficChart = null;
let terminalTypeChart = null;
let compressionChart = null;
let previousStats = null;
let compressionHistory = [];
let updateInterval = null;

// 终端类型映射
const terminalTypeMap = {
    0: '车载终端',
    1: '路侧设备',
    2: '云端服务器'
};

// 初始化图表
function initCharts() {
    // 消息优先级分布图表
    const priorityCtx = document.getElementById('priorityChart').getContext('2d');
    priorityChart = new Chart(priorityCtx, {
        type: 'doughnut',
        data: {
            labels: ['紧急', '高', '中', '低'],
            datasets: [{
                data: [0, 0, 0, 0],
                backgroundColor: [
                    '#ef4444', // 红色 - 紧急
                    '#f59e0b', // 橙色 - 高
                    '#3b82f6', // 蓝色 - 中
                    '#6b7280'  // 灰色 - 低
                ],
                borderWidth: 0,
                hoverOffset: 8
            }]
        },
        options: {
            responsive: true,
            maintainAspectRatio: false,
            plugins: {
                legend: {
                    position: 'bottom',
                    labels: {
                        padding: 20,
                        font: {
                            size: 12
                        }
                    }
                },
                tooltip: {
                    callbacks: {
                        label: function(context) {
                            const label = context.label || '';
                            const value = context.parsed || 0;
                            const total = context.dataset.data.reduce((a, b) => a + b, 0);
                            const percentage = total > 0 ? Math.round((value / total) * 100) : 0;
                            return `${label}: ${value} (${percentage}%)`;
                        }
                    }
                }
            }
        }
    });

    // 消息流量统计图表
    const trafficCtx = document.getElementById('trafficChart').getContext('2d');
    trafficChart = new Chart(trafficCtx, {
        type: 'bar',
        data: {
            labels: ['发送', '接收'],
            datasets: [{
                label: '流量 (KB)',
                data: [0, 0],
                backgroundColor: [
                    'rgba(102, 126, 234, 0.8)',
                    'rgba(118, 75, 162, 0.8)'
                ],
                borderColor: [
                    'rgba(102, 126, 234, 1)',
                    'rgba(118, 75, 162, 1)'
                ],
                borderWidth: 2,
                borderRadius: 8
            }]
        },
        options: {
            responsive: true,
            maintainAspectRatio: false,
            scales: {
                y: {
                    beginAtZero: true,
                    grid: {
                        color: 'rgba(0, 0, 0, 0.05)'
                    }
                },
                x: {
                    grid: {
                        display: false
                    }
                }
            },
            plugins: {
                legend: {
                    display: false
                }
            }
        }
    });

    // 终端类型分布图表
    const terminalTypeCtx = document.getElementById('terminalTypeChart').getContext('2d');
    terminalTypeChart = new Chart(terminalTypeCtx, {
        type: 'pie',
        data: {
            labels: ['车载终端', '路侧设备', '云端服务器'],
            datasets: [{
                data: [0, 0, 0],
                backgroundColor: [
                    'rgba(52, 211, 153, 0.8)',
                    'rgba(59, 130, 246, 0.8)',
                    'rgba(168, 85, 247, 0.8)'
                ],
                borderWidth: 0,
                hoverOffset: 8
            }]
        },
        options: {
            responsive: true,
            maintainAspectRatio: false,
            plugins: {
                legend: {
                    position: 'bottom',
                    labels: {
                        padding: 20,
                        font: {
                            size: 12
                        }
                    }
                },
                tooltip: {
                    callbacks: {
                        label: function(context) {
                            const label = context.label || '';
                            const value = context.parsed || 0;
                            const total = context.dataset.data.reduce((a, b) => a + b, 0);
                            const percentage = total > 0 ? Math.round((value / total) * 100) : 0;
                            return `${label}: ${value} (${percentage}%)`;
                        }
                    }
                }
            }
        }
    });

    // 压缩效率趋势图表
    const compressionCtx = document.getElementById('compressionChart').getContext('2d');
    compressionChart = new Chart(compressionCtx, {
        type: 'line',
        data: {
            labels: [],
            datasets: [{
                label: '压缩效率 (%)',
                data: [],
                borderColor: 'rgba(102, 126, 234, 1)',
                backgroundColor: 'rgba(102, 126, 234, 0.1)',
                borderWidth: 3,
                fill: true,
                tension: 0.4,
                pointRadius: 5,
                pointHoverRadius: 7
            }]
        },
        options: {
            responsive: true,
            maintainAspectRatio: false,
            scales: {
                y: {
                    beginAtZero: true,
                    max: 100,
                    grid: {
                        color: 'rgba(0, 0, 0, 0.05)'
                    }
                },
                x: {
                    grid: {
                        display: false
                    },
                    ticks: {
                        maxRotation: 45,
                        minRotation: 45
                    }
                }
            },
            plugins: {
                legend: {
                    display: true,
                    position: 'top'
                }
            }
        }
    });
}

// 更新状态数据
function updateStatus(data) {
    const currentTime = new Date();
    document.getElementById('lastUpdate').textContent = 
        `上次更新: ${currentTime.toLocaleTimeString('zh-CN')}`;

    document.getElementById('currentConnections').textContent = data.currentConnections;
    document.getElementById('totalMessages').textContent = data.totalMessages;

    if (previousStats) {
        const connChange = data.currentConnections - previousStats.currentConnections;
        const connPercent = previousStats.currentConnections > 0 ? 
            ((connChange / previousStats.currentConnections) * 100).toFixed(1) : 0;
        
        const connChangeElement = document.querySelector('.stat-card:nth-child(1) .stat-change');
        connChangeElement.textContent = `${connChange > 0 ? '+' : ''}${connChange} (${connPercent}%)`;
        connChangeElement.className = `stat-change ${connChange >= 0 ? 'positive' : 'negative'}`;

        const msgChange = data.totalMessages - previousStats.totalMessages;
        const msgPercent = previousStats.totalMessages > 0 ? 
            ((msgChange / previousStats.totalMessages) * 100).toFixed(1) : 0;
        
        const msgChangeElement = document.querySelector('.stat-card:nth-child(2) .stat-change');
        msgChangeElement.textContent = `${msgChange > 0 ? '+' : ''}${msgChange} (${msgPercent}%)`;
        msgChangeElement.className = `stat-change ${msgChange >= 0 ? 'positive' : 'negative'}`;
    }

    previousStats = data;
}

// 更新统计数据
function updateStatistics(data) {
    const compressionRatio = (data.avgCompressionRatio * 100).toFixed(1);
    document.getElementById('compressionRatio').textContent = `${compressionRatio}%`;
    document.getElementById('emergencyMessages').textContent = data.messagesByPriority.emergency;

    // 更新压缩效率趋势
    const now = new Date();
    const timeLabel = now.toLocaleTimeString('zh-CN');
    compressionHistory.push({
        time: timeLabel,
        ratio: compressionRatio
    });

    // 只保留最近20个数据点
    if (compressionHistory.length > 20) {
        compressionHistory.shift();
    }

    // 更新图表
    if (priorityChart) {
        priorityChart.data.datasets[0].data = [
            data.messagesByPriority.emergency,
            data.messagesByPriority.high,
            data.messagesByPriority.medium,
            data.messagesByPriority.low
        ];
        priorityChart.update();
    }

    if (trafficChart) {
        const sentKB = Math.round(data.bytesSent / 1024);
        const receivedKB = Math.round(data.bytesReceived / 1024);
        trafficChart.data.datasets[0].data = [sentKB, receivedKB];
        trafficChart.update();
    }

    if (compressionChart) {
        compressionChart.data.labels = compressionHistory.map(h => h.time);
        compressionChart.data.datasets[0].data = compressionHistory.map(h => h.ratio);
        compressionChart.update();
    }
}

// 更新终端列表
function updateTerminals(data) {
    const tbody = document.getElementById('terminalTableBody');
    const searchTerm = document.getElementById('terminalSearch').value.toLowerCase();
    const typeFilter = document.getElementById('terminalTypeFilter').value;

    if (data.terminals.length === 0) {
        tbody.innerHTML = '<tr><td colspan="5" class="empty-state">暂无终端数据</td></tr>';
        return;
    }

    // 过滤终端
    const filteredTerminals = data.terminals.filter(terminal => {
        const matchesSearch = terminal.id.toLowerCase().includes(searchTerm);
        const matchesType = typeFilter === 'all' || terminal.type.toString() === typeFilter;
        return matchesSearch && matchesType;
    });

    if (filteredTerminals.length === 0) {
        tbody.innerHTML = '<tr><td colspan="5" class="empty-state">没有匹配的终端</td></tr>';
        return;
    }

    // 更新终端类型分布图表
    const typeCounts = { 0: 0, 1: 0, 2: 0 };
    data.terminals.forEach(terminal => {
        typeCounts[terminal.type]++;
    });

    if (terminalTypeChart) {
        terminalTypeChart.data.datasets[0].data = [
            typeCounts[0],
            typeCounts[1],
            typeCounts[2]
        ];
        terminalTypeChart.update();
    }

    // 渲染终端列表
    tbody.innerHTML = filteredTerminals.map(terminal => {
        const statusClass = terminal.connected ? 'status-connected' : 'status-disconnected';
        const statusText = terminal.connected ? '在线' : '离线';
        const typeText = terminalTypeMap[terminal.type] || '未知';
        const lastActive = new Date(terminal.lastActive).toLocaleString('zh-CN');
        
        return `
            <tr>
                <td>${terminal.id}</td>
                <td>${typeText}</td>
                <td><span class="terminal-status ${statusClass}">${statusText}</span></td>
                <td>${terminal.latitude.toFixed(4)}, ${terminal.longitude.toFixed(4)}</td>
                <td>${lastActive}</td>
            </tr>
        `;
    }).join('');
}

// 从API获取数据
async function fetchData() {
    try {
        const [statusRes, statsRes, terminalsRes] = await Promise.all([
            fetch('/api/status'),
            fetch('/api/statistics'),
            fetch('/api/terminals')
        ]);

        if (!statusRes.ok || !statsRes.ok || !terminalsRes.ok) {
            throw new Error('API请求失败');
        }

        const statusData = await statusRes.json();
        const statsData = await statsRes.json();
        const terminalsData = await terminalsRes.json();

        updateStatus(statusData);
        updateStatistics(statsData);
        updateTerminals(terminalsData);

        document.getElementById('systemStatus').className = 'status-status status-online';
        document.getElementById('systemStatus').textContent = '系统在线';

    } catch (error) {
        console.error('获取数据失败:', error);
        document.getElementById('systemStatus').className = 'status-status status-offline';
        document.getElementById('systemStatus').textContent = '系统离线';
    }
}

// 初始化搜索和过滤功能
function initSearchFilters() {
    const searchInput = document.getElementById('terminalSearch');
    const typeFilter = document.getElementById('terminalTypeFilter');

    searchInput.addEventListener('input', () => {
        // 触发终端列表更新
        fetchData();
    });

    typeFilter.addEventListener('change', () => {
        // 触发终端列表更新
        fetchData();
    });
}

// 页面加载完成后初始化
window.addEventListener('DOMContentLoaded', () => {
    initCharts();
    initSearchFilters();
    
    // 初始加载数据
    fetchData();
    
    // 每5秒更新一次数据
    updateInterval = setInterval(fetchData, 5000);
});

// 页面卸载时清理
window.addEventListener('beforeunload', () => {
    if (updateInterval) {
        clearInterval(updateInterval);
    }
});
