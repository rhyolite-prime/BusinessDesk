using System;
using System.ComponentModel.DataAnnotations;
using Abp.Domain.Entities.Auditing;

namespace RhyolitePos.Models;

public class DeliveryConfirmation: FullAuditedEntity<Guid>
{
    [MaxLength(40)]
    public string BotChannel { get; set; }
    [MaxLength(40)]
    public string BotChannelId { get; set; }
    [MaxLength(20)]
    public string ReceiptNo { get; set; }
    [MaxLength(10)]
    public string Code { get; set; }
    public bool IsConfirmed { get; set; }
    public Guid OrderId { get; set; }
}