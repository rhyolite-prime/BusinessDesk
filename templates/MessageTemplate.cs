using System;
using System.ComponentModel.DataAnnotations;
using Abp.Domain.Entities;
using Abp.Domain.Entities.Auditing;

namespace RhyolitePos.Models;

public class MessageTemplate : FullAuditedEntity<Guid>, IMustHaveTenant
{
    [MaxLength(650)]
    public string MessageContent { get; set; }
    [MaxLength(100)]
    public string Alias { get; set; }
    public int TenantId { get; set; }
}