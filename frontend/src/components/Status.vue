<script setup>
import {states} from '../domain'
defineProps({state : String})
const types = {
  completed : 'success',
  cancelled : 'info',
  exception : 'danger',
  pending_payment : 'warning',
  pending_accept : 'warning',
  ready : 'success'
}
</script>
<template><el-tag :type="types[state] || 'primary'" effect="light" round>{{ states[state] || state }}</el-tag></template>
