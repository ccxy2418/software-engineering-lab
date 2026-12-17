<script setup>
import {ref, reactive, onMounted} from 'vue'
import {useRouter} from 'vue-router'
import {Box} from '@element-plus/icons-vue'
import {api} from '../api'
import {toCents, detailPath} from '../domain'
import {useAction, useLoader} from '../composables'
import Feedback from '../components/Feedback.vue'
const areas = ref([]), form = reactive({
                         cabinet : '',
                         pickup_code : '',
                         contact : '',
                         description : '',
                         area_id : null,
                         address : '',
                         fee : '3.00',
                         meal_in_cabinet : false
                       }),
    router = useRouter()
const {busy, error, uncertain, run, retry} = useAction()
const {loading, loadError, load} = useLoader(async () => {
  areas.value = await api.get('/areas');
  form.area_id ||= areas.value[0]?.id
})
onMounted(load)
function submit() {
  let body;
  try {
    body = {...form, fee : toCents(form.fee) }
  } catch (e) {
    error.value = e.message;
    return
  }
  run(() => api.post('/errands', body), b => router.push(detailPath(b)))
}
</script>
<template><div class="page-heading">
  <div>
    <span class="eyebrow">FROM LOCKER TO YOUR DOOR</span>
    <h1>发布柜代送</h1>
    <p>餐已入柜，剩下的一程交给校园配送员。</p>
  </div>
</div>
<Feedback :error="loadError" @retry="load" />
<Feedback :error="error" :busy="busy" @retry="retry" />
<div class="checkout-grid">
  <section class="panel" v-loading="loading">
    <el-form label-position="top" :disabled="busy||uncertain" @submit.prevent="submit">
      <h2>取餐信息</h2>
      <div class="form-grid">
        <el-form-item label="外卖柜点">
          <el-input v-model="form.cabinet" placeholder="例如：北门 1 号柜" maxlength="70" />
        </el-form-item>
        <el-form-item label="取餐码">
          <el-input v-model="form.pickup_code" placeholder="仅授权人员可见" show-password type="password" maxlength="60" />
        </el-form-item>
      </div>
      <el-form-item label="餐品说明">
        <el-input v-model="form.description" placeholder="餐品名称、包装特征，方便配送员核对" maxlength="150" />
      </el-form-item>
      <h2>送达信息</h2>
      <div class="form-grid">
        <el-form-item label="配送区域">
          <el-select v-model="form.area_id" aria-label="配送区域">
            <el-option v-for="a in areas" :key="a.id" :value="a.id" :label="a.name" />
          </el-select>
        </el-form-item>
        <el-form-item label="联系方式">
          <el-input v-model="form.contact" placeholder="便于联系的手机号" maxlength="50" />
        </el-form-item>
      </div>
      <el-form-item label="详细地址">
        <el-input v-model="form.address" placeholder="楼栋、楼层、房间号" maxlength="70" />
      </el-form-item>
      <el-form-item label="配送费（元）">
        <el-input v-model="form.fee" inputmode="decimal" placeholder="0.01–100.00">
          <template #prefix>¥</template>
        </el-input>
      </el-form-item>
      <el-checkbox v-model="form.meal_in_cabinet">我确认餐品已放入外卖柜</el-checkbox>
      <el-button class="full-width publish-button" type="primary" size="large" native-type="submit" :loading="busy" :disabled="!form.meal_in_cabinet||!form.cabinet.trim()||!form.pickup_code.trim()||!form.address.trim()||!form.contact.trim()||!form.description.trim()">模拟付款并发布</el-button>
    </el-form>
  </section>
  <aside class="panel help-panel">
    <el-icon class="help-icon">
      <Box />
    </el-icon>
    <h2>让这一程，更顺利</h2>
    <ol>
      <li>
        <strong>确认餐已入柜</strong>
        <p>填写准确的柜点与取餐码。</p>
      </li>
      <li>
        <strong>等待配送员领取</strong>
        <p>发布后 30 分钟无人领取，会自动取消并全额模拟退款。</p>
      </li>
      <li>
        <strong>送达后确认收货</strong>
        <p>只有你确认完成，才会结算配送收入。</p>
      </li>
    </ol>
    <div class="quiet-note">本版暂不支持照片上传，可通过餐品说明帮助核对。取餐码与联系方式不会出现在任务大厅。</div>
  </aside>
</div></template>
