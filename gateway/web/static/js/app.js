// 全局变量
const UPDATE_INTERVAL = 2000; // 2秒更新一次
let messageTrendChart = null;
let connectionTrendChart = null;
let latencyChart = null;
let fragmentChart = null;

// 数据历史记录
let messageHistory = [];
let connectionHistory = [];
let latencyHistory = [];
let fragmentHistory = [];
const MAX_HISTORY_POINTS = 20;

// 初始化图表
function initCharts() {
    // 消息流量趋势图
    const messageCtx = document.getElementById('message-trend-chart').getContext('2d');
    messageTrendChart = new Chart(messageCtx, {
        type: 'line',
        data: {
            labels: [],
            datasets: [{
                label: '消息/秒',
                data: [],
                borderColor: '#667eea',
                backgroundColor: 'rgba(102, 126, 234, 0.1)',
                borderWidth: 2,
                fill: true,
                tension: 0.4,
                pointRadius: 3,
                pointHoverRadius: 5
            }]
        },
        options: {
            responsive: true,
            maintainAspectRatio: false,
            plugins: {
                legend: {
                    display: true,
                    position: 'top'
                },
                tooltip: {
                    mode: 'index',
                    intersect: false
                }
            },
            scales: {
                y: {
                    beginAtZero: true,
                    title: {
                        display: true,
                        text: '消息数'
                    }
                },
                x: {
                    title: {
                        display: true,
                        text: '时间'
                    }
                }
            },
            interaction: {
                mode: 'nearest',
                axis: 'x',
                intersect: false
            }
        }
    });

    // 连接数变化图
    const connectionCtx = document.getElementById('connection-trend-chart').getContext('2d');
    connectionTrendChart = new Chart(connectionCtx, {
        type: 'line',
        data: {
            labels: [],
            datasets: [{
                label: '当前连接数',
                data: [],
                borderColor: '#f56565',
                backgroundColor: 'rgba(245, 101, 101, 0.1)',
                borderWidth: 2,
                fill: true,
                tension: 0.4,
                pointRadius: 3,
                pointHoverRadius: 5
            }]
        },
        options: {
            responsive: true,
            maintainAspectRatio: false,
            plugins: {
                legend: {
                    display: true,
                    position: 'top'
                }
            },
            scales: {
                y: {
                    beginAtZero: true,
                    title: {
                        display: true,
                        text: '连接数'
                    }
                },
                x: {
                    title: {
                        display: true,
                        text: '时间'
                    }
                }
            }
        }
    });

    // 延迟分布图
    const latencyCtx = document.getElementById('latency-chart').getContext('2d');
    latencyChart = new Chart(latencyCtx, {
        type: 'bar',
        data: {
            labels: ['平均延迟', '最大延迟'],
            datasets: [{
                label: '延迟(ms)',
                data: [0, 0],
                backgroundColor: [
                    'rgba(72, 187, 120, 0.8)',
                    'rgba(245, 101, 101, 0.8)'
                ],
                borderColor: [
                    'rgba(72, 187, 120, 1)',
                    'rgba(245, 101, 101, 1)'
                ],
                borderWidth: 1
            }]
        },
        options: {
            responsive: true,
            maintainAspectRatio: false,
            plugins: {
                legend: {
                    display: false
                }
            },
            scales: {
                y: {
                    beginAtZero: true,
                    title: {
                        display: true,
                        text: '延迟(ms)'
                    }
                }
            }
        }
    });

    // 分片处理统计图
    const fragmentCtx = document.getElementById('fragment-chart').getContext('2d');
    fragmentChart = new Chart(fragmentCtx, {
        type: 'doughnut',
        data: {
            labels: ['总分片数', '重组成功', '分片确认', '缺失请求'],
            datasets: [{
                data: [0, 0, 0, 0],
                backgroundColor: [
                    'rgba(102, 126, 234, 0.8)',
                    'rgba(72, 187, 120, 0.8)',
                    'rgba(246, 201, 72, 0.8)',
                    'rgba(245, 101, 101, 0.8)'
                ],
                borderColor: [
                    'rgba(102, 126, 234, 1)',
                    'rgba(72, 187, 120, 1)',
                    'rgba(246, 201, 72, 1)',
                    'rgba(245, 101, 101, 1)'
                ],
                borderWidth: 1
            }]
        },
        options: {
            responsive: true,
            maintainAspectRatio: false,
            plugins: {
                legend: {
                    position: 'bottom'
                }
            }
        }
    });
}

// 更新图表数据
function updateCharts(data) {
    const timestamp = new Date().toLocaleTimeString();

    // 更新消息流量趋势图
    if (messageHistory.length >= MAX_HISTORY_POINTS) {
        messageHistory.shift();
        messageTrendChart.data.labels.shift();
        messageTrendChart.data.datasets[0].data.shift();
    }
    messageHistory.push(data.messageStats.messagesPerSecond);
    messageTrendChart.data.labels.push(timestamp);
    messageTrendChart.data.datasets[0].data.push(data.messageStats.messagesPerSecond);
    messageTrendChart.update('none');

    // 更新连接数变化图
    if (connectionHistory.length >= MAX_HISTORY_POINTS) {
        connectionHistory.shift();
        connectionTrendChart.data.labels.shift();
        connectionTrendChart.data.datasets[0].data.shift();
    }
    connectionHistory.push(data.connectionStats.currentConnections);
    connectionTrendChart.data.labels.push(timestamp);
    connectionTrendChart.data.datasets[0].data.push(data.connectionStats.currentConnections);
    connectionTrendChart.update('none');

    // 更新延迟分布图
    latencyChart.data.datasets[0].data[0] = data.messageStats.avgLatency;
    latencyChart.data.datasets[0].data[1] = data.messageStats.maxLatency;
    latencyChart.update('none');

    // 更新分片处理统计图
    fragmentChart.data.datasets[0].data[0] = data.fragmentStats.totalFragments;
    fragmentChart.data.datasets[0].data[1] = data.fragmentStats.reassembledMessages;
    fragmentChart.data.datasets[0].data[2] = data.fragmentStats.fragmentAcknowledgments;
    fragmentChart.data.datasets[0].data[3] = data.fragmentStats.missingFragmentRequests;
    fragmentChart.update('none');
}

// 更新概览数据
function updateOverview(data) {
    document.getElementById('total-connections').textContent = data.connectionStats.currentConnections;
    document.getElementById('messages-per-second').textContent = data.messageStats.messagesPerSecond;
    document.getElementById('avg-latency').textContent = data.messageStats.avgLatency.toFixed(2);
    document.getElementById('cluster-nodes').textContent = data.clusterStats.activeNodes;
}

// 更新详细数据
function updateDetails(data) {
    // 连接统计
    document.getElementById('current-connections').textContent = data.connectionStats.currentConnections;
    document.getElementById('max-connections').textContent = data.connectionStats.maxConnections;
    document.getElementById('total-connections-detail').textContent = data.connectionStats.totalConnections;
    document.getElementById('closed-connections').textContent = data.connectionStats.closedConnections;

    // 消息统计
    document.getElementById('total-messages').textContent = data.messageStats.totalMessages;
    document.getElementById('messages-per-second-detail').textContent = data.messageStats.messagesPerSecond;
    document.getElementById('avg-latency-detail').textContent = data.messageStats.avgLatency.toFixed(2);
    document.getElementById('max-latency').textContent = data.messageStats.maxLatency;

    // 集群状态
    document.getElementById('active-nodes').textContent = data.clusterStats.activeNodes;
    document.getElementById('total-nodes').textContent = data.clusterStats.totalNodes;
    document.getElementById('cluster-messages').textContent = data.clusterStats.totalMessages;
    document.getElementById('cluster-errors').textContent = data.clusterStats.errorCount;

    // 分片状态
    document.getElementById('total-fragments').textContent = data.fragmentStats.totalFragments;
    document.getElementById('reassembled-messages').textContent = data.fragmentStats.reassembledMessages;
    document.getElementById('fragment-acknowledgments').textContent = data.fragmentStats.fragmentAcknowledgments;
    document.getElementById('missing-fragment-requests').textContent = data.fragmentStats.missingFragmentRequests;
}

// 获取监控数据
async function fetchMonitorData() {
    try {
        const response = await fetch('/api/monitor');
        if (!response.ok) {
            throw new Error('HTTP error! status: ' + response.status);
        }
        const data = await response.json();
        
        updateOverview(data);
        updateDetails(data);
        updateCharts(data);
    } catch (error) {
        console.error('获取监控数据失败:', error);
        // 添加加载失败的视觉提示
        document.querySelectorAll('.stat-value').forEach(el => {
            el.classList.add('loading');
        });
    }
}

// 更新当前时间
function updateCurrentTime() {
    const now = new Date();
    const timeString = now.toLocaleString('zh-CN', {
        year: 'numeric',
        month: '2-digit',
        day: '2-digit',
        hour: '2-digit',
        minute: '2-digit',
        second: '2-digit'
    });
    document.getElementById('current-time').textContent = timeString;
}

// 标签页切换
function initTabSwitching() {
    const tabButtons = document.querySelectorAll('.tab-button');
    const tabContents = document.querySelectorAll('.tab-content');

    tabButtons.forEach(button => {
        button.addEventListener('click', () => {
            const tabName = button.getAttribute('data-tab');
            
            // 移除所有活跃状态
            tabButtons.forEach(btn => btn.classList.remove('active'));
            tabContents.forEach(content => content.classList.remove('active'));
            
            // 添加当前活跃状态
            button.classList.add('active');
            document.getElementById(tabName + '-tab').classList.add('active');
        });
    });
}

// 初始化应用
function initApp() {
    // 初始化图表
    initCharts();
    
    // 初始化标签页切换
    initTabSwitching();
    
    // 首次加载数据
    fetchMonitorData();
    
    // 启动定时更新
    setInterval(fetchMonitorData, UPDATE_INTERVAL);
    setInterval(updateCurrentTime, 1000);
    
    // 初始化时间显示
    updateCurrentTime();
    
    console.log('分布式消息网关监控系统已启动');
}

// 页面加载完成后初始化应用
if (document.readyState === 'loading') {
    document.addEventListener('DOMContentLoaded', initApp);
} else {
    initApp();
}
