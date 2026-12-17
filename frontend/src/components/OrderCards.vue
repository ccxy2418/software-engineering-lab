<script setup>
import Status from './Status.vue'
import {money, time, detailPath} from '../domain'
defineProps({items : {type : Array, default : () => []}})
</script>
<template><el-empty v-if="!items.length" description="暂时没有订单，新的进度会在这里出现" />
<div v-else class="order-list">
  <router-link v-for="b in items" :key="b.id" :to="detailPath(b)" class="order-card">
    <div class="order-icon">{{ b.kind === 'order' ? '餐' : '送' }}</div>
    <div class="order-info">
      <div class="row">
        <strong>{{ b.kind === 'order' ? '校内点餐' : b.cabinet }} <span class="muted">#{{ b.id }}</span>
      </strong>
      <Status :state="b.state" />
    </div>
    <p>{{ b.address }}</p>
    <small>{{ time(b.created_at) }}<span v-if="b.cancel_pending"> · 有取消申请</span>
  </small>
</div>
<div class="order-price">{{ money(b.amount) }}<small>查看详情 →</small>
</div>
</router-link>
</div></template>
