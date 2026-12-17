<script setup>
import {computed, onMounted, ref} from 'vue'
import {useRoute, useRouter} from 'vue-router'
import {api} from '../api'
import {user, role, homeFor} from '../session'
import {money, time, states, refunds, terminal} from '../domain'
import {useAction, useLoader} from '../composables'
import Feedback from '../components/Feedback.vue'
import Status from '../components/Status.vue'
const route = useRoute(), router = useRouter(), b = ref(null), myStores = ref([]),
    credentials = ref(null), dialog = ref(false), operation = ref(''), reason = ref(''),
    decision = ref('refund'), responsibility = ref('courier'), approve = ref(true)
const endpoint = `/${route.params.kind === 'order' ? 'orders' : 'errands'}/${route.params.id}`
const {busy, error, uncertain, run, retry} = useAction()
const secretAction = useAction()
const {loading, loadError, load} = useLoader(async () => {
  credentials.value = null
  b.value = await api.get(endpoint)
  if (user.value.merchant) myStores.value = await api.get('/stores/mine')
})
onMounted(load)
const isOwner = computed(() => b.value?.owner_id === user.value?.id && role.value === 'customer')
const isMerchant = computed(() => role.value === 'merchant' &&
                                  myStores.value.some(s => s.id === b.value?.store_id))
const isCourier =
    computed(() => role.value === 'courier' && b.value?.task?.courier_id === user.value?.id &&
                   user.value?.qualification === 'active')
const isAdmin = computed(() => role.value === 'admin' && user.value?.admin)
const canRead = computed(() => b.value?.kind === 'errand' &&
                               (isOwner.value || (isCourier.value && !terminal(b.value)) ||
                                (isAdmin.value && b.value.state === 'exception' &&
                                 b.value.exception_admin === user.value.id)))
const steps=computed(()=>b.value?.kind==='order'?['pending_payment','pending_accept','preparing','ready','delivering','delivered','completed']:['waiting_claim','claimed','delivering','delivered','completed'])
function act(name, body = {}) {
  const snapshot = structuredClone(body);
  run(() => api.post(`${endpoint}/${name}`, snapshot), async () => {
    dialog.value = false;
    await load()
  }, load)
}
function open(name) {
  operation.value = name;
  reason.value = '';
  decision.value = 'refund';
  responsibility.value = 'courier';
  approve.value = true;
  dialog.value = true
}
function submitDialog() {
  const body = {reason : reason.value};
  if (operation.value === 'resolve')
    Object.assign(body, {decision : decision.value, responsibility : responsibility.value});
  if (operation.value === 'decide-cancel')
    body.approve = approve.value;
  act(operation.value, body)
}
const actionNames = {
  'cancel' : '申请取消',
  'reject' : '拒绝订单',
  'decide-cancel' : '处理取消申请',
  'exception' : '上报配送异常',
  'resolve' : '处理异常'
}
</script>
<template><div class="page-heading">
  <div>
    <span class="eyebrow">ORDER JOURNEY</span>
    <h1>{{ route.params.kind==='order'?'订单详情':'柜代送详情' }} <span class="muted">#{{ route.params.id }}</span>
  </h1>
  <p>每一步都有记录，每一程都看得见。</p>
</div>
<div class="actions">
  <el-button @click="router.push(homeFor(role))">返回工作台</el-button>
  <el-button :loading="loading" @click="load">刷新状态</el-button>
</div>
</div>
<Feedback :error="loadError" @retry="load" />
<Feedback :error="error" :busy="busy" @retry="retry" />
<div v-if="b" v-loading="loading">
  <section class="panel status-panel">
    <div class="row">
      <div>
        <span class="muted">当前状态</span>
        <h2 data-testid="business-state">{{ states[b.state] }}</h2>
      </div>
      <Status :state="b.state" />
    </div>
    <div v-if="!terminal(b)&&b.state!=='exception'" class="journey">
      <div v-for="(s,index) in steps" :key="s" :class="{done:index<=steps.indexOf(b.state)}">
        <i>{{ index+1 }}</i>
        <span>{{ states[s] }}</span>
      </div>
    </div>
    <p v-if="b.kind==='order'&&b.task" class="quiet-note">配送进度：{{ states[b.task.state] }}<span v-if="b.state==='preparing'&&b.task.state==='claimed'"> · 配送员已领取，商家出餐后才可取餐。</span>
  </p>
  <el-alert v-if="b.cancel_pending" title="取消申请处理中，当前业务状态保持不变。" type="warning" :closable="false" show-icon />
  <p v-if="b.state==='pending_payment'" class="muted">请于 {{ time(b.created_at+600) }} 前完成模拟付款，超时将自动关闭。</p>
  <p v-if="b.state==='pending_accept'" class="muted">等待商家接单；截至 {{ time(b.paid_at+300) }} 未接单将自动取消并退款。</p>
  <p v-if="b.state==='waiting_claim'" class="muted">领取截止时间：{{ time(b.published_at+1800) }}</p>
  <p v-if="b.cancel_reason" class="muted">取消原因／处理说明：{{ b.cancel_reason }}</p>
  <p v-if="b.exception_reason" class="danger-text">异常说明：{{ b.exception_reason }}</p>
  <p v-if="b.resolution">处理结果：{{ b.resolution }}</p>
  <div class="actions action-bar">
    <template v-if="isOwner">
      <el-button v-if="b.state==='pending_payment'" type="primary" :loading="busy" :disabled="uncertain" @click="act('pay')">模拟付款 {{ money(b.amount) }}</el-button>
      <el-button v-if="b.state==='delivered'" type="primary" :loading="busy" :disabled="uncertain" @click="act('complete')">确认收货</el-button>
      <el-button v-if="['pending_payment','pending_accept','preparing','ready','waiting_claim','claimed'].includes(b.state)&&!b.cancel_pending" :disabled="busy||uncertain" @click="open('cancel')">申请取消</el-button>
      <span v-if="['delivering','exception'].includes(b.state)" class="muted">如需取消或处理配送问题，请联系管理员。</span>
    </template>
    <template v-if="isMerchant">
      <el-button v-if="b.state==='pending_accept'" type="primary" :loading="busy" :disabled="uncertain" @click="act('accept')">接单并开始制作</el-button>
      <el-button v-if="b.state==='pending_accept'" type="danger" plain :disabled="busy||uncertain" @click="open('reject')">拒单</el-button>
      <el-button v-if="b.state==='preparing'" type="primary" :loading="busy" :disabled="uncertain" @click="act('ready')">确认出餐</el-button>
    </template>
    <template v-if="isCourier">
      <el-button v-if="b.task.state==='claimed'" type="primary" :loading="busy" :disabled="uncertain||!(b.state==='ready'||b.state==='claimed')" @click="act('pickup')">确认取餐</el-button>
      <el-button v-if="b.state==='delivering'" type="primary" :loading="busy" :disabled="uncertain" @click="act('deliver')">标记已送达</el-button>
      <el-button v-if="!terminal(b)&&b.state!=='exception'" :disabled="busy||uncertain" @click="open('exception')">上报异常</el-button>
    </template>
    <el-button v-if="b.cancel_pending&&(isMerchant||(b.kind==='errand'&&isCourier))" type="warning" :disabled="busy||uncertain" @click="open('decide-cancel')">处理取消申请</el-button>
    <template v-if="isAdmin">
      <el-button v-if="b.task&&!terminal(b)&&b.state!=='exception'" :disabled="busy||uncertain" @click="open('exception')">登记异常</el-button>
      <el-button v-if="b.state==='exception'&&!b.exception_admin" type="primary" :loading="busy" @click="act('assign-exception')">领取异常处理</el-button>
      <el-button v-if="b.state==='exception'&&b.exception_admin===user.id" type="primary" :disabled="busy||uncertain" @click="open('resolve')">处理异常</el-button>
      <el-button v-if="b.refund?.state==='failed'" type="warning" :loading="busy" :disabled="uncertain" @click="act('retry-refund')">重试退款</el-button>
    </template>
  </div>
</section>
<div class="checkout-grid">
  <section class="panel">
    <h2>{{ b.kind==='order'?'餐品明细':'取餐与送达' }}</h2>
    <div v-for="item in b.items" :key="item.dish_id" class="cart-line">
      <div>
        <h3>{{ item.name }}</h3>
        <span class="muted">成交单价 {{ money(item.price) }}</span>
      </div>
      <strong>× {{ item.quantity }}</strong>
    </div>
    <dl class="detail-list">
      <template v-if="b.cabinet">
        <dt>柜点</dt>
        <dd>{{ b.cabinet }}</dd>
        <dt>餐品说明</dt>
        <dd>{{ b.description }}</dd>
      </template>
      <dt>送达地址</dt>
      <dd>{{ b.address }}</dd>
      <dt>创建时间</dt>
      <dd>{{ time(b.created_at) }}</dd>
      <dt>领取时间</dt>
      <dd>{{ time(b.task?.claimed_at) }}</dd>
      <dt>送达时间</dt>
      <dd>{{ time(b.task?.delivered_at) }}</dd>
    </dl>
    <div v-if="canRead" class="credential-box">
      <h3>受保护的取餐资料</h3>
      <p class="muted small">仅发布者、有效承接人和当前处理异常的管理员可查看。</p>
      <Feedback :error="secretAction.error.value" @retry="secretAction.retry" />
      <el-button :loading="secretAction.busy.value" @click="credentials?credentials=null:secretAction.run(()=>api.get(endpoint+'/credentials'),result=>credentials=result)">{{ credentials?'隐藏资料':'查看取餐资料' }}</el-button>
      <dl v-if="credentials" class="detail-list">
        <dt>取餐码</dt>
        <dd data-testid="pickup-code">{{ credentials.pickup_code }}</dd>
        <dt>联系方式</dt>
        <dd>{{ credentials.contact }}</dd>
        <dt>资料到期</dt>
        <dd>{{ time(credentials.created_at+604800) }}</dd>
      </dl>
    </div>
  </section>
  <section class="panel">
    <h2>费用与付款</h2>
    <dl class="detail-list">
      <dt>配送费</dt>
      <dd>{{ money(b.fee) }}</dd>
      <dt>应付合计</dt>
      <dd class="price">{{ money(b.amount) }}</dd>
      <dt>付款状态</dt>
      <dd>{{ b.payment?'已支付':'未支付' }}</dd>
      <template v-if="b.payment">
        <dt>实付金额</dt>
        <dd>{{ money(b.payment.amount) }}</dd>
      </template>
      <dt>退款进度</dt>
      <dd>{{ b.refund?refunds[b.refund.state]:'无退款记录' }}</dd>
      <template v-if="b.refund">
        <dt>退款金额</dt>
        <dd>{{ money(b.refund.amount) }}</dd>
      </template>
      <template v-if="b.kind==='errand'">
        <dt>配送结算</dt>
        <dd>{{ b.settlement?money(b.settlement.amount):'尚未结算' }}</dd>
      </template>
    </dl>
    <p class="quiet-note">全部资金操作为模拟。取消状态与退款进度分别展示，请以付款和退款记录为准。</p>
  </section>
</div>
</div>
<el-dialog v-model="dialog" :title="actionNames[operation]" width="500px" :close-on-click-modal="false" :show-close="!busy&&!uncertain">
  <el-form label-position="top" :disabled="busy||uncertain" @submit.prevent="submitDialog">
    <el-form-item v-if="operation==='decide-cancel'" label="处理决定">
      <el-radio-group v-model="approve">
        <el-radio :value="true">同意取消</el-radio>
        <el-radio :value="false">拒绝取消</el-radio>
      </el-radio-group>
    </el-form-item>
    <template v-if="operation==='resolve'">
      <el-form-item label="处理决定">
        <el-select v-model="decision">
          <el-option label="全额退款并结案" value="refund" />
          <el-option label="不退款并结案" value="no_refund" :disabled="b?.kind==='errand'&&!b?.task?.picked_at" />
          <el-option v-if="b?.kind==='order'" label="恢复原配送阶段" value="resume" />
        </el-select>
      </el-form-item>
      <el-form-item label="责任方">
        <el-select v-model="responsibility">
          <el-option label="配送员" value="courier" />
          <el-option label="商家" value="merchant" />
          <el-option label="顾客" value="customer" />
          <el-option label="其他" value="other" />
        </el-select>
      </el-form-item>
    </template>
    <el-form-item label="原因或说明">
      <el-input v-model="reason" type="textarea" :rows="3" maxlength="60" />
    </el-form-item>
    <el-button native-type="submit" type="primary" :loading="busy" :disabled="!reason.trim()">提交处理</el-button>
  </el-form>
  <Feedback :error="error" :busy="busy" @retry="retry" />
</el-dialog></template>
